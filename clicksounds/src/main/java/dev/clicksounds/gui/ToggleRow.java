package dev.clicksounds.gui;

import net.minecraft.client.MinecraftClient;
import net.minecraft.client.gui.Click;
import net.minecraft.client.gui.DrawContext;
import net.minecraft.client.gui.screen.narration.NarrationMessageBuilder;
import net.minecraft.client.gui.tooltip.Tooltip;
import net.minecraft.client.gui.widget.ClickableWidget;
import net.minecraft.text.Text;

import java.util.function.BooleanSupplier;
import java.util.function.Consumer;

/** A setting row: its name on the left, a switch on the right. Click anywhere on it to flip it. */
public class ToggleRow extends ClickableWidget {
    private final BooleanSupplier get;
    private final Consumer<Boolean> set;
    private final ToggleSwitch sw;

    public ToggleRow(int x, int y, int w, String label, BooleanSupplier get, Consumer<Boolean> set, String tip) {
        super(x, y, w, 20, Text.literal(label));
        this.get = get;
        this.set = set;
        this.sw = new ToggleSwitch(0, 0, get, set);
        if (tip != null) setTooltip(Tooltip.of(Text.literal(tip)));
    }

    @Override
    public void onClick(Click click, boolean doubled) {
        set.accept(!get.getAsBoolean());
    }

    @Override
    protected void renderWidget(DrawContext ctx, int mouseX, int mouseY, float delta) {
        int x = getX(), y = getY(), w = getWidth(), h = getHeight();
        boolean hot = isHovered() || isFocused();
        ctx.fill(x, y, x + w, y + h, hot ? 0x40FFFFFF : 0x24FFFFFF);
        if (hot) ctx.drawStrokedRectangle(x, y, w, h, 0x60FFFFFF);
        var tr = MinecraftClient.getInstance().textRenderer;
        ctx.drawTextWithShadow(tr, tr.trimToWidth(getMessage().getString(), w - 38), x + 6, y + 6, Theme.TEXT);
        sw.draw(ctx, x + w - 29, y + 4, get.getAsBoolean(), false);
    }

    @Override
    protected void appendClickableNarrations(NarrationMessageBuilder builder) {
        appendDefaultNarrations(builder);
    }
}
