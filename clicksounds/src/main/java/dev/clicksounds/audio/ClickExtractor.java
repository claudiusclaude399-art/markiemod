package dev.clicksounds.audio;

/**
 * Finds the press (and release) inside a chunk of mic audio recorded around the moment you
 * clicked, and cuts each out tightly: starts right at the attack, ends once it has died away,
 * with tiny fades so it never pops.
 *
 * The mic delivers audio a bit late (driver buffering), so the press is searched for in a wide
 * window around the press time. The delay found there is then reused to find the release
 * precisely, since the gap between press and release is known exactly.
 */
public final class ClickExtractor {
    private ClickExtractor() {}

    /** The cut-out take plus where it sat in the segment (for highlighting it on the live wave). */
    public record Result(Take take, int start, int end) {}

    /**
     * @param seg        mic audio, first sample = frame {@code segStart}
     * @param pressMark  mic frame when the press happened
     * @param releaseMark mic frame when the release happened, or -1 if unknown
     * @return the take, or null if no click clearly louder than the background noise was heard
     */
    public static Result extract(float[] seg, long segStart, long pressMark, long releaseMark, float rate) {
        float[] x = removeDc(seg);
        float noise = quietestRms(x, (int) (rate * 0.03f));
        int ms = Math.max(1, (int) (rate / 1000f));

        int pm = (int) (pressMark - segStart);
        int pressOn = onset(x, Math.max(0, pm - 250 * ms), Math.min(x.length, pm + 350 * ms), 0, noise, rate);
        if (pressOn < 0) return null;

        int relOn = -1;
        if (releaseMark >= 0) {
            int lag = Math.max(-50 * ms, Math.min(300 * ms, pressOn - pm));
            int expected = (int) (releaseMark - segStart) + lag;
            int from = Math.max(pressOn + 10 * ms, expected - 40 * ms);
            int to = Math.min(x.length, expected + 80 * ms);
            if (to - from > 5 * ms) relOn = attack(x, from, to, noise, rate);
        }

        int pressEnd = Math.min(x.length, pressOn + 400 * ms);
        if (relOn >= 0) pressEnd = Math.min(pressEnd, relOn - ms);
        float[] press = cut(x, pressOn, pressEnd, noise, rate);
        float[] release = relOn >= 0 ? cut(x, relOn, Math.min(x.length, relOn + 350 * ms), noise, rate) : null;
        int end = relOn >= 0 ? relOn + release.length : pressOn + press.length;
        return new Result(new Take(press, release), pressOn, end);
    }

    /**
     * For continuous recording, where clicks can be milliseconds apart: the mic delay is already
     * known, so every mark below is where its sound is <em>expected</em> in the audio. Each sound
     * is looked for in a tight window around its mark, and cut off before the next one begins.
     *
     * @param pressAt   expected frame of the press sound
     * @param releaseAt expected frame of the release sound, or -1
     * @param nextAt    expected frame of the next sound of any input (the cut never runs into it), or -1
     * @return the take, or null if there's no clear click where it should be
     */
    public static Result extractAt(float[] seg, long segStart, long pressAt, long releaseAt, long nextAt, float rate) {
        float[] x = removeDc(seg);
        float noise = quietestRms(x, (int) (rate * 0.03f));
        int ms = Math.max(1, (int) (rate / 1000f));
        int limit = nextAt >= 0 ? (int) Math.min(x.length, nextAt - segStart - 2 * ms) : x.length;

        int pi = (int) (pressAt - segStart);
        int pressOn = attack(x, Math.max(3 * ms, pi - 20 * ms), Math.min(limit, pi + 30 * ms), noise, rate);
        if (pressOn < 0) return null;

        int relOn = -1;
        if (releaseAt >= 0) {
            int ri = (int) (releaseAt - segStart);
            int from = Math.max(pressOn + 10 * ms, ri - 20 * ms), to = Math.min(limit, ri + 30 * ms);
            if (to - from > 5 * ms) relOn = attack(x, from, to, noise, rate);
        }
        int pressEnd = Math.min(limit, pressOn + 400 * ms);
        if (relOn >= 0) pressEnd = Math.min(pressEnd, relOn - ms);
        if (pressEnd - pressOn < 8 * ms) return null; // too squeezed to be a usable click
        float[] press = cut(x, pressOn, pressEnd, noise, rate);
        float[] release = null;
        if (relOn >= 0) {
            int relEnd = Math.min(limit, relOn + 350 * ms);
            if (relEnd - relOn >= 8 * ms) release = cut(x, relOn, relEnd, noise, rate);
        }
        int end = release != null ? relOn + release.length : pressOn + press.length;
        return new Result(new Take(press, release), pressOn, end);
    }

    /** Start of the first strong transient in [from, to), with 3 ms of pre-roll; -1 if nothing there. */
    static int onset(float[] x, int from, int to, int lowerBound, float noise, float rate) {
        float peak = maxAbs(x, from, to);
        if (peak < 0.003f || peak < noise * 6f) return -1;
        // the first transient that gets reasonably close to the loudest point
        // (picks the press rather than a louder release if both are in range)
        // (and clearly above the hiss, so a stray noise spike can't start it early)
        float trigger = Math.max(peak * 0.35f, noise * 5.5f);
        int first = from;
        while (first < to && Math.abs(x[first]) < trigger) first++;
        // walk back to where the attack actually begins
        int win = Math.max(1, (int) (rate * 0.001f));
        int limit = Math.max(lowerBound, first - (int) (rate * 0.025f));
        // (a 1 ms slice of plain hiss peaks at ~3x its RMS, so stay above that or we'd walk into the noise)
        float floor = Math.max(peak * 0.06f, noise * 4.5f);
        int on = first;
        while (on - win > limit && maxAbs(x, on - win, on) > floor) on -= win;
        return Math.max(lowerBound, on - (int) (rate * 0.003f));
    }

    /**
     * Start of the strongest <em>new</em> attack in [from, to): the 1 ms block whose loudness jumps
     * the most above the 3 ms just before it. A press that is still ringing out only ever gets
     * quieter, so it is never mistaken for the release. -1 if there is no clear jump.
     */
    static int attack(float[] x, int from, int to, float noise, float rate) {
        int blk = Math.max(1, (int) (rate * 0.001f));
        int first = Math.max(0, from - 3 * blk);
        int n = (to - first) / blk;
        if (n < 4) return -1;
        float[] e = new float[n];
        for (int k = 0; k < n; k++) e[k] = maxAbs(x, first + k * blk, first + (k + 1) * blk);
        float min = Math.max(0.003f, noise * 6f);
        int best = -1;
        float bestJump = 0f;
        for (int k = 3; k < n; k++) {
            float prev = Math.max(e[k - 1], Math.max(e[k - 2], e[k - 3]));
            // let the attack build over a couple of blocks
            float here = Math.max(e[k], k + 1 < n ? e[k + 1] : 0f);
            if (here < min || here < prev * 2.5f) continue;
            float jump = here - prev;
            if (jump > bestJump) { bestJump = jump; best = k; }
        }
        if (best < 0) return -1;
        // the first block of this rise
        while (best > 3 && e[best - 1] > e[best - 2] * 1.5f && e[best - 1] > min * 0.5f) best--;
        return Math.max(from - 3 * blk, first + best * blk - 2 * blk);
    }

    /**
     * Copies [start, maxEnd) and trims it where the sound has really died away: once its ring-out
     * sinks into the mic's own background hiss (measured on 10 ms windows, so the hiss itself can't
     * keep it open), plus a little extra. Only that inaudible end is faded. If the sound is still
     * ringing when it reaches {@code maxEnd} (where the release or the next click starts), it gets
     * just a 5 ms fade so the cut doesn't pop, rather than a long fade that shortens it.
     */
    static float[] cut(float[] x, int start, int maxEnd, float noise, float rate) {
        maxEnd = Math.min(maxEnd, x.length);
        float peak = maxAbs(x, start, maxEnd);
        int win = Math.max(1, (int) (rate * 0.010f));
        // the ring-out of a real click goes down to ~-50 dB before it's gone; stop only at the hiss
        float tail = Math.max(peak * 0.003f, noise * 1.6f);
        int lastLoud = start;
        for (int w = start; w < maxEnd; w += win) {
            int we = Math.min(maxEnd, w + win);
            double sum = 0;
            for (int i = w; i < we; i++) sum += x[i] * x[i];
            if (Math.sqrt(sum / Math.max(1, we - w)) > tail) lastLoud = we;
        }
        int extra = (int) (rate * 0.030f);
        boolean limited = lastLoud + extra > maxEnd;                       // stopped while still ringing
        boolean extend = limited && maxEnd - start > (int) (rate * 0.03f); // long enough to continue it
        int end = Math.min(maxEnd, lastLoud + extra);
        end = Math.max(end, Math.min(maxEnd, start + (int) (rate * 0.04f)));

        float[] out = new float[Math.max(1, end - start)];
        System.arraycopy(x, start, out, 0, Math.min(out.length, x.length - start));
        if (extend) out = ringOut(out, peak, noise, rate);

        int fadeIn = Math.min(out.length / 4, (int) (rate * 0.0015f));
        for (int i = 0; i < fadeIn; i++) out[i] *= i / (float) fadeIn;
        // fade only what's past the audible part; a sound stopped while ringing gets a short 5 ms
        // fade (or a 10 ms one after its made-up ring-out, which has already died away by then)
        int ms5 = (int) (rate * 0.005f), fadeOut;
        if (extend) fadeOut = Math.min(out.length / 4, 2 * ms5);
        else if (limited) fadeOut = Math.min(out.length / 4, ms5);
        else fadeOut = Math.min(out.length / 4, Math.max(ms5, Math.min(end - lastLoud, (int) (rate * 0.030f))));
        for (int i = 0; i < fadeOut; i++) {
            float g = (float) (0.5 + 0.5 * Math.cos(Math.PI * (i + 1) / fadeOut));
            out[out.length - fadeOut + i] *= g;
        }
        return out;
    }

    /**
     * A sound that had to stop while still ringing (its release or the next click began) gets the
     * rest of its ring-out made up: short random grains of its own last 40 ms, overlapped with
     * smooth windows and decaying at the rate it was already dying away, until it reaches the hiss.
     * Random grains (not one repeated) so it never turns into a buzz.
     */
    static float[] ringOut(float[] c, float peak, float noise, float rate) {
        int g = Math.max(16, (int) (rate * 0.012f)), hop = g / 2, src = (int) (rate * 0.040f);
        if (c.length < src + g) return c;
        double a = rms(c, c.length - 2 * hop, c.length), b = rms(c, c.length - 4 * hop, c.length - 2 * hop);
        if (a <= 1e-9) return c;
        // decay per hop, from how fast it was already dying away (sensible limits)
        double d = b > 1e-9 ? Math.pow(a / b, 0.5) : 0.8;
        d = Math.max(0.55, Math.min(0.9, d));
        double floor = Math.max(peak * 0.0018, noise * 1.2);
        int hops = 0;
        for (double lvl = a; lvl > floor && hops < 60; lvl *= d) hops++;
        if (hops == 0) return c;

        int len = c.length + hops * hop + hop;
        float[] out = new float[len];
        // the original, with its last half-grain faded out under a Hann half...
        System.arraycopy(c, 0, out, 0, c.length);
        for (int i = 0; i < hop; i++) {
            double w = Math.cos(Math.PI / 2 * (i + 0.5) / hop);
            out[c.length - hop + i] *= (float) (w * w);
        }
        // ...and overlapping Hann grains continue it (50 % overlap of Hann windows sums to 1)
        java.util.Random r = new java.util.Random(c.length * 31L + Float.floatToIntBits(peak));
        double gain = 1.0;
        for (int k = 0; k <= hops; k++) {
            int from = c.length - src + r.nextInt(src - g);
            boolean flip = r.nextBoolean() && k > 0;
            int at = c.length - hop + k * hop;
            for (int i = 0; i < g && at + i < len; i++) {
                double w = Math.sin(Math.PI * (i + 0.5) / g);
                // the first grain only needs its second half (its first half is the original's fade)
                if (k == 0 && i < hop) continue;
                float smp = c[from + (flip ? g - 1 - i : i)] * (flip ? -1 : 1);
                out[at + i] += (float) (smp * w * w * gain);
            }
            gain *= d;
        }
        return out;
    }

    private static double rms(float[] x, int from, int to) {
        double sum = 0;
        int n = 0;
        for (int i = Math.max(0, from); i < Math.min(x.length, to); i++) { sum += x[i] * x[i]; n++; }
        return n == 0 ? 0 : Math.sqrt(sum / n);
    }

    private static float[] removeDc(float[] seg) {
        double mean = 0;
        for (float v : seg) mean += v;
        mean /= Math.max(1, seg.length);
        float[] x = new float[seg.length];
        for (int i = 0; i < seg.length; i++) x[i] = (float) (seg[i] - mean);
        return x;
    }

    private static float maxAbs(float[] x, int from, int to) {
        float m = 0f;
        for (int i = Math.max(0, from); i < Math.min(x.length, to); i++) m = Math.max(m, Math.abs(x[i]));
        return m;
    }

    private static float quietestRms(float[] x, int win) {
        if (x.length <= win || win < 2) return 0f;
        double best = Double.MAX_VALUE;
        for (int s = 0; s + win <= x.length; s += win / 2) {
            double sum = 0;
            for (int i = s; i < s + win; i++) sum += x[i] * x[i];
            if (sum > 0) best = Math.min(best, sum / win); // all-zero = before the mic started, ignore
        }
        return best == Double.MAX_VALUE ? 0f : (float) Math.sqrt(best);
    }
}
