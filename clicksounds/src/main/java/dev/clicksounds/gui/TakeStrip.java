package dev.clicksounds.gui;

import dev.clicksounds.audio.SampleBank;
import dev.clicksounds.audio.Take;
import net.minecraft.client.MinecraftClient;
import net.minecraft.client.gui.Click;
import net.minecraft.client.gui.DrawContext;
import net.minecraft.client.gui.screen.narration.NarrationMessageBuilder;
import net.minecraft.client.gui.tooltip.Tooltip;
import net.minecraft.client.gui.widget.ClickableWidget;
import net.minecraft.client.sound.SoundManager;
import net.minecraft.text.Text;

import java.util.ArrayList;
import java.util.List;

/** A row of tiny sound waves, one per take of a device; click to hear a random one as in game. */
public class TakeStrip extends ClickableWidget {
    private static final int MAX = 10;
    private final SampleBank bank;
    private final Runnable onClick, onEmpty;
    private List<Take> shown = List.of();
    private final List<Waveforms.TakeShape> shapes = new ArrayList<>();

    public TakeStrip(int x, int y, int w, int h, SampleBank bank, Runnable onClick, Runnable onEmpty) {
        super(x, y, w, h, Text.literal("Sounds"));
        this.bank = bank;
        this.onClick = onClick;
        this.onEmpty = onEmpty;
        setTooltip(Tooltip.of(Text.literal(bank.isEmpty() ? "No sounds yet: click to record some"
            : "Click to hear a random one, the way it sounds in game")));
    }

    private void refresh() {
        List<Take> t = bank.faceTakes();
        if (t == shown) return;
        shown = t;
        shapes.clear();
        int n = Math.min(MAX, t.size());
        if (n == 0) return;
        int slot = (getWidth() - 4) / n;
        int longest = 0;
        for (int i = 0; i < n; i++) longest = Math.max(longest, t.get(i).timelineLength());
        for (int i = 0; i < n; i++) shapes.add(new Waveforms.TakeShape(t.get(i), Math.max(4, slot - 2), longest));
    }

    @Override
    protected void renderWidget(DrawContext ctx, int mouseX, int mouseY, float delta) {
        refresh();
        int x = getX(), y = getY(), w = getWidth(), h = getHeight();
        boolean hot = isHovered() || isFocused();
        ctx.fill(x, y, x + w, y + h, hot ? 0xFF161C25 : 0xFF0C0F14);
        ctx.drawStrokedRectangle(x, y, w, h, hot ? 0xA0FFFFFF : Theme.BORDER);
        if (shapes.isEmpty()) {
            var tr = MinecraftClient.getInstance().textRenderer;
            String s = "no sounds yet";
            ctx.drawTextWithShadow(tr, s, x + (w - tr.getWidth(s)) / 2, y + (h - 8) / 2, Theme.FAINT);
            return;
        }
        float peak = bank.peak();
        float gain = peak > 0 ? 0.95f / peak : 1f;
        int slot = (w - 4) / shapes.size();
        for (int i = 0; i < shapes.size(); i++) {
            Waveforms.TakeShape sh = shapes.get(i);
            sh.draw(ctx, x + 3 + i * slot, y + 2, h - 4, gain, SampleBank.previewPosition(sh.take));
        }
    }

    @Override
    public void onClick(Click click, boolean doubled) {
        if (bank.isEmpty()) { if (onEmpty != null) onEmpty.run(); }
        else if (onClick != null) onClick.run();
    }

    @Override
    public void playDownSound(SoundManager soundManager) {
        if (bank.isEmpty()) super.playDownSound(soundManager); // a sound plays anyway otherwise
    }

    @Override
    protected void appendClickableNarrations(NarrationMessageBuilder builder) {
        appendDefaultNarrations(builder);
    }
}
