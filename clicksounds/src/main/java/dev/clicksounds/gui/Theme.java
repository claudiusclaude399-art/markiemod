package dev.clicksounds.gui;

import net.minecraft.client.font.TextRenderer;
import net.minecraft.client.gui.DrawContext;

/** Shared look: dark panels, one accent colour, small drawing helpers. */
public final class Theme {
    public static final int ACCENT = 0xFF5FB4FF, ACCENT_DIM = 0xFF2E5C85;
    public static final int PANEL = 0xC8101318, PANEL_HEAD = 0xE01A2029, BORDER = 0xFF2C3440, BORDER_HI = 0xFF46546A;
    public static final int TEXT = 0xFFE8ECF2, MUTED = 0xFF8C96A5, FAINT = 0xFF5A6372;
    public static final int ON = 0xFF3FB950, OFF = 0xFF3A414C, REC = 0xFFFF4D4D;

    private Theme() {}

    /** A card: translucent body, 1 px border, optional header strip of {@code headH} px. */
    public static void panel(DrawContext ctx, int x, int y, int w, int h, int headH) {
        ctx.fill(x, y, x + w, y + h, PANEL);
        if (headH > 0) {
            ctx.fill(x, y, x + w, y + headH, PANEL_HEAD);
            ctx.fill(x, y + headH, x + w, y + headH + 1, BORDER);
        }
        ctx.drawStrokedRectangle(x, y, w, h, BORDER);
    }

    /** Screen title with an accent underline. */
    public static void title(DrawContext ctx, TextRenderer tr, String text, int cx, int y) {
        int w = tr.getWidth(text);
        ctx.drawTextWithShadow(tr, text, cx - w / 2, y, TEXT);
        ctx.fill(cx - w / 2, y + 10, cx + w / 2 + 1, y + 11, ACCENT);
    }

    /** A filled pixel circle of radius 2 or 3. */
    public static void dot(DrawContext ctx, int cx, int cy, int r, int color) {
        for (int dy = -r; dy <= r; dy++) {
            int half = (int) Math.round(Math.sqrt(r * r - dy * dy + 0.5));
            ctx.fill(cx - half, cy + dy, cx + half + 1, cy + dy + 1, color);
        }
    }

    /** Pulsing red recording light with "REC". */
    public static void rec(DrawContext ctx, TextRenderer tr, int x, int y) {
        double t = (System.currentTimeMillis() % 1200) / 1200.0;
        int a = (int) (140 + 115 * Math.cos(t * Math.PI * 2));
        dot(ctx, x + 3, y + 4, 3, (a << 24) | (REC & 0xFFFFFF));
        ctx.drawTextWithShadow(tr, "REC", x + 10, y, REC);
    }

    /** An activity light that flashes when {@code lastNanos} is recent and fades out. */
    public static void activity(DrawContext ctx, int cx, int cy, long lastNanos) {
        double age = (System.nanoTime() - lastNanos) / 1e9;
        float k = lastNanos == 0 || age < 0 ? 0f : (float) Math.max(0, 1 - age / 0.35);
        dot(ctx, cx, cy, 2, 0xFF262C35);
        if (k > 0) dot(ctx, cx, cy, 2, ((int) (255 * k) << 24) | 0x5FE07C);
    }

    /** Mixes two ARGB colours. */
    public static int mix(int a, int b, float t) {
        t = Math.max(0f, Math.min(1f, t));
        int r = 0;
        for (int sh = 0; sh < 32; sh += 8) {
            int ca = (a >>> sh) & 0xFF, cb = (b >>> sh) & 0xFF;
            r |= Math.round(ca + (cb - ca) * t) << sh;
        }
        return r;
    }
}
