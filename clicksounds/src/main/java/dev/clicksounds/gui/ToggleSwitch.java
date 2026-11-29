package dev.clicksounds.gui;

import net.minecraft.client.gui.Click;
import net.minecraft.client.gui.DrawContext;
import net.minecraft.client.gui.screen.narration.NarrationMessageBuilder;
import net.minecraft.client.gui.widget.ClickableWidget;
import net.minecraft.text.Text;

import java.util.function.BooleanSupplier;
import java.util.function.Consumer;

/** A small on/off switch whose knob slides across. */
public class ToggleSwitch extends ClickableWidget {
    private final BooleanSupplier get;
    private final Consumer<Boolean> set;
    private float knob = -1f;

    public ToggleSwitch(int x, int y, BooleanSupplier get, Consumer<Boolean> set) {
        super(x, y, 24, 12, Text.empty());
        this.get = get;
        this.set = set;
    }

    @Override
    public void onClick(Click click, boolean doubled) {
        set.accept(!get.getAsBoolean());
    }

    @Override
    protected void renderWidget(DrawContext ctx, int mouseX, int mouseY, float delta) {
        draw(ctx, getX(), getY(), get.getAsBoolean(), isHovered() || isFocused());
    }

    /** Draws a switch (also used by {@link ToggleRow}). */
    void draw(DrawContext ctx, int x, int y, boolean on, boolean hot) {
        float target = on ? 1f : 0f;
        if (knob < 0) knob = target;
        knob += (target - knob) * 0.35f;
        if (Math.abs(target - knob) < 0.01f) knob = target;
        int track = Theme.mix(Theme.OFF, Theme.ON, knob);
        ctx.fill(x + 1, y, x + 23, y + 12, track);
        ctx.fill(x, y + 1, x + 24, y + 11, track);
        if (hot) ctx.drawStrokedRectangle(x, y, 24, 12, 0x80FFFFFF);
        int kx = x + 1 + Math.round(knob * 12);
        ctx.fill(kx + 1, y + 1, kx + 10, y + 11, 0xFFF2F4F7);
        ctx.fill(kx, y + 2, kx + 11, y + 10, 0xFFF2F4F7);
    }

    @Override
    protected void appendClickableNarrations(NarrationMessageBuilder builder) {
        appendDefaultNarrations(builder);
    }
}
