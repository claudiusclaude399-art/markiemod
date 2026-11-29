package dev.clicksounds.gui;

import dev.clicksounds.ClickConfig;
import dev.clicksounds.ClickSoundsClient;
import dev.clicksounds.audio.AudioEngine;
import dev.clicksounds.audio.Desk;
import dev.clicksounds.audio.Noise;
import net.minecraft.client.gui.DrawContext;
import net.minecraft.client.gui.screen.Screen;
import net.minecraft.client.gui.tooltip.Tooltip;
import net.minecraft.client.gui.widget.ButtonWidget;
import net.minecraft.client.gui.widget.SliderWidget;
import net.minecraft.text.Text;

import java.util.Locale;

/** Settings in three tabs: Clicks (types and timing), Sound (stereo and inputs), Noise. */
public class SoundOptionsScreen extends Screen {
    private enum Tab { CLICKS("Clicks"), SOUND("Sound"), NOISE("Noise");
        final String label; Tab(String l) { label = l; } }

    private static Tab tab = Tab.CLICKS; // remembered while the game runs
    private final Screen parent;
    private int top, left, right;
    private long lastPreview;

    public SoundOptionsScreen(Screen parent) {
        super(Text.literal("Sound options"));
        this.parent = parent;
    }

    Screen parent() {
        return parent;
    }

    @Override
    protected void init() {
        int cx = this.width / 2, w = 152;
        left = cx - w - 3;
        right = cx + 3;
        top = Math.max(26, this.height / 2 - 100);

        int tw = (2 * w + 6 - 8) / 3, tx = left;
        for (Tab t : Tab.values()) {
            ButtonWidget b = ButtonWidget.builder(Text.literal(t.label), x -> { tab = t; clearAndInit(); }).dimensions(tx, top, tw, 20).build();
            b.active = t != tab;
            addDrawableChild(b);
            tx += tw + 4;
        }
        int y = top + 30;
        switch (tab) {
            case CLICKS -> {
                addDrawableChild(new ToggleRow(left, y, w, "Release sounds", () -> ClickConfig.releaseSounds, v -> ClickConfig.releaseSounds = v,
                    "Also play a release sound when you let go of a button or key, like a real click."));
                addDrawableChild(new ToggleRow(right, y, w, "Extra variation", () -> ClickConfig.variation, v -> ClickConfig.variation = v,
                    "Tiny random pitch and volume change on every play, so it never sounds like a loop."));
                y += 24;
                addDrawableChild(new ToggleRow(left, y, w, "Soft clicks", () -> ClickConfig.softClicks, v -> ClickConfig.softClicks = v,
                    "Spamming the same key or button uses the pack's soft clicks, if it has any."));
                addDrawableChild(new MsSlider(right, y, w, 20, "Spam faster than", 20, 500, ClickConfig.softMs, v -> ClickConfig.softMs = v));
                y += 24;
                addDrawableChild(new ToggleRow(left, y, w, "Hard clicks", () -> ClickConfig.hardClicks, v -> ClickConfig.hardClicks = v,
                    "The first press after a pause uses the pack's hard clicks, if it has any."));
                addDrawableChild(new MsSlider(right, y, w, 20, "Pause over", 200, 5000, ClickConfig.hardMs, v -> ClickConfig.hardMs = v));
            }
            case SOUND -> {
                addDrawableChild(new ToggleRow(left, y, w, "Desk stereo", () -> ClickConfig.deskStereo, v -> { ClickConfig.deskStereo = v; previewDesk(); },
                    "Like a real desk: the keyboard on the left (every key at its own spot), the mouse on the right."));
                addDrawableChild(new SliderWidget(right, y, w, 20, Text.empty(), ClickConfig.stereoWidth) {
                    { updateMessage(); }
                    @Override protected void updateMessage() { setMessage(Text.literal("Desk width: " + Math.round(value * 100) + "%")); }
                    @Override protected void applyValue() {
                        ClickConfig.stereoWidth = (float) value;
                        long now = System.currentTimeMillis();
                        if (now - lastPreview > 400) { lastPreview = now; previewDesk(); }
                    }
                }).setTooltip(Tooltip.of(Text.literal("How far left / right the keyboard and mouse are. Plays a key, then a click.")));
                y += 24 + 46; // the desk diagram goes here
                addDrawableChild(new ToggleRow(left, y, w, "Scroll sounds", () -> ClickConfig.scrollSounds, v -> ClickConfig.scrollSounds = v,
                    "A sound for every scroll wheel notch, if the mouse pack has scroll sounds."));
                addDrawableChild(new ToggleRow(right, y, w, "Sounds in menus", () -> ClickConfig.inMenus, v -> ClickConfig.inMenus = v,
                    "Also play sounds while a menu or the chat is open (typing in chat, clicking in your inventory)."));
                y += 24;
                addDrawableChild(new ToggleRow(left, y, w, "Keybind clicks", () -> ClickConfig.keybindClicks, v -> ClickConfig.keybindClicks = v,
                    "If Attack, Use Item or Pick Block is bound to a keyboard key, pressing it in game plays the mouse click sound."));
            }
            case NOISE -> {
                addDrawableChild(new ToggleRow(left, y, w, "Background noise", () -> ClickConfig.noise, v -> ClickConfig.noise = v,
                    "A quiet loop of mic / room noise under the clicks, so they don't sound pasted onto silence."));
                addDrawableChild(new VolumeSlider(right, y, w, 20, "Noise volume", ClickConfig.noiseVolume, v -> ClickConfig.noiseVolume = v, null));
                y += 24 + 52; // the noise wave goes here
                addDrawableChild(ButtonWidget.builder(Text.literal("Record noise"), b -> client.setScreen(new RecordNoiseScreen(this)))
                    .dimensions(left, y, w, 20).tooltip(Tooltip.of(Text.literal("Record 6 seconds of your room / mic hiss for mouse pack '"
                        + ClickSoundsClient.MOUSE.pack() + "'. Stay quiet while it records."))).build());
                addDrawableChild(ButtonWidget.builder(Text.literal("Reload noise"), b -> Noise.reload())
                    .dimensions(right, y, w, 20).tooltip(Tooltip.of(Text.literal("Re-read noise.wav after changing the file."))).build());
            }
        }
        addDrawableChild(ButtonWidget.builder(Text.literal("Done"), b -> close())
            .dimensions(cx - 100, Math.min(this.height - 24, top + 176), 200, 20).build());
    }

    /** A key on the left, then a mouse click on the right. */
    private void previewDesk() {
        ClickSoundsClient.KEYBOARD.previewRandom("a", Math.max(0.3f, ClickConfig.keyboardVolume), false, ClickConfig.releaseSounds, Desk.key("a"), 0);
        ClickSoundsClient.MOUSE.previewRandom("left", Math.max(0.3f, ClickConfig.mouseVolume), false, ClickConfig.releaseSounds, Desk.mouse(), 260);
    }

    @Override
    public void renderBackground(DrawContext ctx, int mouseX, int mouseY, float delta) {
        super.renderBackground(ctx, mouseX, mouseY, delta);
        Theme.panel(ctx, left - 6, top + 24, right + 152 - left + 12, 146, 0);
    }

    @Override
    public void render(DrawContext ctx, int mouseX, int mouseY, float delta) {
        super.render(ctx, mouseX, mouseY, delta);
        int cx = this.width / 2;
        Theme.title(ctx, this.textRenderer, "Sound options", cx, Math.max(4, top - 18));
        // underline the open tab
        int tw = (2 * 152 + 6 - 8) / 3, tx = left + tab.ordinal() * (tw + 4);
        ctx.fill(tx + 4, top + 18, tx + tw - 4, top + 20, Theme.ACCENT);
        int y = top + 30;
        switch (tab) {
            case CLICKS -> {
                y += 3 * 24 + 6;
                line(ctx, "Which click plays:", y, Theme.TEXT);
                line(ctx, "§bSoft§7  same key or button again within " + ClickConfig.softMs + " ms", y + 12, Theme.MUTED);
                line(ctx, "§cHard§7  first press after " + ClickConfig.hardMs + " ms of quiet", y + 24, Theme.MUTED);
                line(ctx, "§fNormal§7  everything else (also when a pack has none)", y + 36, Theme.MUTED);
            }
            case SOUND -> desk(ctx, y + 26);
            case NOISE -> noise(ctx, y + 26);
        }
    }

    private void line(DrawContext ctx, String s, int y, int color) {
        ctx.drawTextWithShadow(this.textRenderer, this.textRenderer.trimToWidth(s, 310), left + 2, y, color);
    }

    /** A strip from left to right showing where the keyboard keys and the mouse sit in stereo. */
    private void desk(DrawContext ctx, int y) {
        int cx = this.width / 2, half = 150, h = 40;
        ctx.fill(cx - half, y, cx + half, y + h, 0xFF0C0F14);
        ctx.drawStrokedRectangle(cx - half, y, 2 * half, h, Theme.BORDER);
        ctx.fill(cx, y + 2, cx + 1, y + h - 2, 0xFF262C35);
        ctx.drawTextWithShadow(this.textRenderer, "L", cx - half + 3, y + 3, Theme.FAINT);
        ctx.drawTextWithShadow(this.textRenderer, "R", cx + half - 8, y + 3, Theme.FAINT);
        // keyboard: from the far-left keys to Enter, with W A S D and Space marked
        int k0 = cx + Math.round(Desk.key("grave.accent") * half), k1 = cx + Math.round(Desk.key("enter") * half);
        int ky = y + 14;
        ctx.fill(Math.min(k0, k1) - 1, ky, Math.max(k0, k1) + 2, ky + 10, 0xFF2A3442);
        ctx.drawStrokedRectangle(Math.min(k0, k1) - 1, ky, Math.max(k0, k1) - Math.min(k0, k1) + 3, 10, Theme.BORDER_HI);
        for (String k : new String[]{"w", "a", "s", "d", "space"}) {
            int kx = cx + Math.round(Desk.key(k) * half);
            ctx.fill(kx, ky + 2, kx + 1, ky + 8, Theme.ACCENT);
        }
        String kl = "keyboard";
        ctx.drawTextWithShadow(this.textRenderer, kl, (k0 + k1) / 2 - this.textRenderer.getWidth(kl) / 2, ky + 13, Theme.MUTED);
        // mouse
        int mx = cx + Math.round(Desk.mouse() * half);
        ctx.fill(mx - 3, ky - 1, mx + 4, ky + 11, 0xFF2A3442);
        ctx.drawStrokedRectangle(mx - 3, ky - 1, 7, 12, Theme.ACCENT);
        ctx.fill(mx, ky, mx + 1, ky + 4, Theme.ACCENT);
        String ml = "mouse";
        ctx.drawTextWithShadow(this.textRenderer, ml, mx - this.textRenderer.getWidth(ml) / 2, ky + 13, Theme.MUTED);
        // light up whatever just played
        Theme.activity(ctx, mx, ky - 5, ClickSoundsClient.MOUSE.lastPlayNanos);
        Theme.activity(ctx, (k0 + k1) / 2, ky - 5, ClickSoundsClient.KEYBOARD.lastPlayNanos);
    }

    /** The noise loop's wave with a playhead, and where it comes from. */
    private void noise(DrawContext ctx, int y) {
        int cx = this.width / 2, w = 300, h = 30, x = cx - w / 2;
        ctx.fill(x, y, x + w, y + h, 0xFF0C0F14);
        ctx.drawStrokedRectangle(x, y, w, h, Theme.BORDER);
        float[] d = Noise.data();
        String info;
        if (d == null) {
            String s = "no noise in mouse pack '" + ClickSoundsClient.MOUSE.pack() + "' yet";
            ctx.drawTextWithShadow(this.textRenderer, s, cx - this.textRenderer.getWidth(s) / 2, y + 11, Theme.FAINT);
            info = "Record some, or put a noise.wav in the pack (Geometry Dash packs often have one).";
        } else {
            float[] env = Waveforms.envelope(d, 0, d.length, w - 2);
            float pk = 0f;
            for (float v : env) pk = Math.max(pk, v);
            boolean playing = AudioEngine.loopLevel() > 0f;
            Waveforms.bars(ctx, env, x + 1, y + 1, h - 2, pk > 0 ? 0.95f / pk : 1f, playing ? 0xFF7CE07C : 0xFF3A5A40);
            if (playing) {
                int head = x + 1 + (int) ((long) AudioEngine.loopPosition() * (w - 2) / d.length);
                ctx.fill(head, y, head + 1, y + h, 0xFFFFFFFF);
            }
            info = String.format(Locale.ROOT, "%s from '%s', %.1f s loop%s", Noise.file().getFileName(), ClickSoundsClient.MOUSE.pack(),
                d.length / AudioEngine.RATE, playing ? "" : ClickConfig.noise ? " (muted)" : " (off)");
        }
        ctx.drawTextWithShadow(this.textRenderer, this.textRenderer.trimToWidth(info, 310), left + 2, y + h + 6, Theme.MUTED);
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
