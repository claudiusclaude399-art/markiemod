package dev.clicksounds.gui;

import dev.clicksounds.ClickConfig;
import dev.clicksounds.ClickSoundsClient;
import dev.clicksounds.audio.AudioEngine;
import dev.clicksounds.audio.Devices;
import dev.clicksounds.audio.Genre;
import dev.clicksounds.audio.Noise;
import dev.clicksounds.audio.SampleBank;
import net.fabricmc.loader.api.FabricLoader;
import net.minecraft.client.gui.DrawContext;
import net.minecraft.client.gui.screen.Screen;
import net.minecraft.client.gui.tooltip.Tooltip;
import net.minecraft.client.gui.widget.ButtonWidget;
import net.minecraft.text.Text;
import net.minecraft.util.Formatting;

import java.util.ArrayList;
import java.util.List;
import java.util.function.Consumer;
import java.util.function.Supplier;

/** Main menu: a card for the mouse and one for the keyboard, then recording and settings. */
public class ClickSoundsScreen extends Screen {
    static final int WHITE = 0xFFFFFFFF, GRAY = 0xFFAAAAAA, DARK_GRAY = 0xFF777777, GREEN = 0xFF55FF55,
        RED = 0xFFFF5555, YELLOW = 0xFFFFFF55;

    private static final int CARD_W = 152, CARD_H = 128, HEAD = 16;

    private final Screen parent;
    private String status = "";
    private int statusColor = GRAY;
    private long statusAt;
    private int top, left, right;

    public ClickSoundsScreen(Screen parent) {
        super(Text.literal("Click Sounds"));
        this.parent = parent;
    }

    public void setStatus(String s, int color) {
        status = s;
        statusColor = color;
        statusAt = System.currentTimeMillis();
    }

    @Override
    protected void init() {
        int cx = this.width / 2;
        left = cx - CARD_W - 3;
        right = cx + 3;
        top = Math.max(24, this.height / 2 - 108);

        card(left, true);
        card(right, false);

        int y = top + CARD_H + 6;
        int full = right + CARD_W - left;
        addDrawableChild(ButtonWidget.builder(Text.literal("● ").formatted(Formatting.RED).append(Text.literal("Auto record").formatted(Formatting.WHITE)),
            b -> client.setScreen(new AutoRecordScreen(this))).dimensions(left, y, CARD_W, 20).tooltip(Tooltip.of(Text.literal(
                "The easy way: just click, scroll and type normally. Every press is caught and sorted into the right "
                    + "button / key and soft / normal / hard by itself."))).build());
        addDrawableChild(ButtonWidget.builder(Text.literal("Sound options"), b -> client.setScreen(new SoundOptionsScreen(this)))
            .dimensions(right, y, CARD_W, 20).tooltip(Tooltip.of(Text.literal(
                "Release sounds, soft / hard clicks, desk stereo, scroll, keybind clicks and background noise."))).build());
        y += 24;
        int third = (full - 8) / 3;
        addDrawableChild(deviceButton(left, y, third, "Mic", Devices.microphones(), () -> ClickConfig.micDevice,
            v -> ClickConfig.micDevice = v, "Microphone used for recording. Click to switch."));
        addDrawableChild(deviceButton(left + third + 4, y, third, "Out", Devices.outputs(), () -> ClickConfig.outputDevice,
            v -> { ClickConfig.outputDevice = v; AudioEngine.reopen(); },
            "Where the sounds play. Default is your speakers / headphones (OBS and Discord desktop audio pick it up). "
                + "Pick a virtual audio cable to send the clicks only to your stream."));
        addDrawableChild(ButtonWidget.builder(Text.literal("Done"), b -> close()).dimensions(left + 2 * (third + 4), y, full - 2 * (third + 4), 20).build());
    }

    /** One device's card: pack, its sounds as waves, volume, and the way into its clickpack. */
    private void card(int x, boolean mouse) {
        SampleBank bank = mouse ? ClickSoundsClient.MOUSE : ClickSoundsClient.KEYBOARD;
        int in = x + 6, w = CARD_W - 12;
        addDrawableChild(new ToggleSwitch(x + CARD_W - 30, top + 2,
            () -> mouse ? ClickConfig.mouseEnabled : ClickConfig.keyboardEnabled,
            v -> { if (mouse) ClickConfig.mouseEnabled = v; else ClickConfig.keyboardEnabled = v; ClickConfig.save(); }))
            .setTooltip(Tooltip.of(Text.literal((mouse ? "Mouse" : "Keyboard") + " sounds on / off")));

        int y = top + HEAD + 5;
        String label = this.textRenderer.trimToWidth(bank.pack(), w - 40);
        addDrawableChild(ButtonWidget.builder(Text.empty().append(Text.literal("Pack: ").formatted(Formatting.GRAY)).append(Text.literal(label)),
            b -> client.setScreen(new PackPickerScreen(this, mouse))).dimensions(in, y, w, 20).tooltip(Tooltip.of(Text.literal(
                "Switch clickpack (" + bank.summary() + ")"))).build());
        y += 34;
        addDrawableChild(new TakeStrip(in, y, w, 20, bank,
            () -> bank.previewRandom(null, Math.max(0.3f, mouse ? ClickConfig.mouseVolume : ClickConfig.keyboardVolume),
                ClickConfig.variation, ClickConfig.releaseSounds, 0f, 0),
            () -> client.setScreen(new AutoRecordScreen(this))));
        y += 24;
        addDrawableChild(new VolumeSlider(in, y, w, 20, "Volume", mouse ? ClickConfig.mouseVolume : ClickConfig.keyboardVolume,
            v -> { if (mouse) ClickConfig.mouseVolume = v; else ClickConfig.keyboardVolume = v; },
            () -> bank.previewRandom(mouse ? ClickConfig.mouseVolume : ClickConfig.keyboardVolume, ClickConfig.variation, ClickConfig.releaseSounds)));
        y += 24;
        addDrawableChild(ButtonWidget.builder(Text.literal(mouse ? "Edit buttons & scroll" : "Edit keys"),
            b -> client.setScreen(new PackScreen(this, mouse, Genre.NORMAL))).dimensions(in, y, w, 20).tooltip(Tooltip.of(Text.literal(
                (mouse ? "Each button and the scroll wheel" : "All keys, W A S D, Space and any other key")
                    + ": see every take as a sound wave, play them, redo or record clicks / soft / hard."))).build());
    }

    private static ButtonWidget deviceButton(int x, int y, int w, String label, List<String> found,
                                             Supplier<String> get, Consumer<String> set, String tip) {
        List<String> options = new ArrayList<>();
        options.add("");
        options.addAll(found);
        if (!options.contains(get.get())) options.add(get.get()); // saved device currently unplugged
        return ButtonWidget.builder(deviceLabel(label, get.get()), btn -> {
            int i = options.indexOf(get.get());
            set.accept(options.get((i + 1) % options.size()));
            btn.setMessage(deviceLabel(label, get.get()));
            ClickConfig.save();
        }).dimensions(x, y, w, 20).tooltip(Tooltip.of(Text.literal(tip + "\nNow: " + (get.get().isEmpty() ? "system default" : get.get())))).build();
    }

    private static Text deviceLabel(String label, String device) {
        return Text.empty().append(Text.literal(label + ": ").formatted(Formatting.GRAY)).append(Text.literal(device.isEmpty() ? "Default" : device));
    }

    @Override
    public void renderBackground(DrawContext ctx, int mouseX, int mouseY, float delta) {
        super.renderBackground(ctx, mouseX, mouseY, delta);
        Theme.panel(ctx, left, top, CARD_W, CARD_H, HEAD);
        Theme.panel(ctx, right, top, CARD_W, CARD_H, HEAD);
    }

    @Override
    public void render(DrawContext ctx, int mouseX, int mouseY, float delta) {
        super.render(ctx, mouseX, mouseY, delta);
        int cx = this.width / 2;
        Theme.title(ctx, this.textRenderer, "Click Sounds", cx, Math.max(4, top - 18));
        String version = FabricLoader.getInstance().getModContainer(ClickSoundsClient.MOD_ID)
            .map(m -> "v" + m.getMetadata().getVersion().getFriendlyString()).orElse("");
        ctx.drawTextWithShadow(this.textRenderer, version, right + CARD_W - this.textRenderer.getWidth(version), Math.max(4, top - 18), Theme.FAINT);

        cardText(ctx, left, true);
        cardText(ctx, right, false);

        if (!status.isEmpty()) {
            float age = (System.currentTimeMillis() - statusAt) / 1000f;
            if (age < 8f) {
                int a = (int) (255 * Math.min(1f, (8f - age) / 1.5f));
                int y = Math.min(this.height - 11, top + CARD_H + 54);
                String s = this.textRenderer.trimToWidth(status, this.width - 8);
                ctx.drawCenteredTextWithShadow(this.textRenderer, s, cx, y, (Math.max(8, a) << 24) | (statusColor & 0xFFFFFF));
            }
        }
    }

    private void cardText(DrawContext ctx, int x, boolean mouse) {
        SampleBank bank = mouse ? ClickSoundsClient.MOUSE : ClickSoundsClient.KEYBOARD;
        boolean on = mouse ? ClickConfig.mouseEnabled : ClickConfig.keyboardEnabled;
        Theme.activity(ctx, x + 8, top + 8, bank.lastPlayNanos);
        ctx.drawTextWithShadow(this.textRenderer, mouse ? "MOUSE" : "KEYBOARD", x + 15, top + 4, on ? Theme.TEXT : Theme.FAINT);
        int y = top + HEAD + 5 + 23;
        String summary = bank.summary();
        if (mouse && Noise.file() != null && ClickConfig.noise && !summary.contains("noise")) summary += " + noise";
        ctx.drawTextWithShadow(this.textRenderer, this.textRenderer.trimToWidth(summary, CARD_W - 12), x + 6, y,
            bank.isEmpty() ? Theme.FAINT : Theme.MUTED);
    }

    @Override
    public void removed() {
        ClickConfig.save();
    }

    @Override
    public void close() {
        if (this.client != null) this.client.setScreen(parent);
    }
}
