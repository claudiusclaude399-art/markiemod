package dev.clicksounds.audio;

import dev.clicksounds.ClickConfig;
import dev.clicksounds.ClickSoundsClient;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import java.util.Locale;

/**
 * Background mic noise, like Geometry Dash clickbot packs: a recording of the room / mic hiss
 * (noise.wav or whitenoise.wav in the pack) loops quietly under the clicks so they don't sound
 * like they're pasted onto dead silence. Taken from the mouse pack, at the same loudness as its
 * clicks.
 */
public final class Noise {
    private static final List<String> NAMES = List.of("noise", "whitenoise", "background", "bgnoise");
    private static final float MAX_SECONDS = 30f;

    private static volatile Path file;
    private static volatile float[] data;

    private Noise() {}

    /** The noise file of a pack, if it has one: in the pack folder, its mouse/ folder or player1/. */
    public static Path find(String pack) {
        Path root = Packs.packsDir().resolve(pack);
        for (Path dir : List.of(root, root.resolve(Packs.MOUSE), root.resolve("player1"))) {
            for (String n : NAMES) {
                for (String ext : List.of(".wav", ".ogg", ".WAV", ".OGG")) {
                    Path p = dir.resolve(n + ext);
                    if (Files.isRegularFile(p)) return p;
                }
            }
        }
        return null;
    }

    /** Where a recorded noise goes for a pack. */
    public static Path target(String pack) {
        Path existing = find(pack);
        return existing != null && existing.getFileName().toString().toLowerCase(Locale.ROOT).endsWith(".wav")
            ? existing : Packs.packsDir().resolve(pack).resolve("noise.wav");
    }

    public static Path file() {
        return file;
    }

    /** The loop as it plays (null if there's none). */
    public static float[] data() {
        return data;
    }

    /** Loads the mouse pack's noise (or clears it if it has none). */
    public static void reload() {
        Path p = find(ClickSoundsClient.MOUSE.pack());
        file = p;
        if (p == null) {
            data = null;
            AudioEngine.setLoop(null);
            return;
        }
        try {
            float[] d = Wav.read(p, MAX_SECONDS);
            data = seamless(d);
            AudioEngine.setLoop(data);
            ClickSoundsClient.LOG.info("Noise: {} ({} s)", Packs.packsDir().relativize(p), String.format(Locale.ROOT, "%.1f", d.length / AudioEngine.RATE));
        } catch (Exception e) {
            file = null;
            data = null;
            AudioEngine.setLoop(null);
            ClickSoundsClient.LOG.warn("Could not read noise file {}", p, e);
        }
    }

    /** Called every tick: noise on only while enabled, sounds are on, and nothing is being recorded. */
    public static void update() {
        boolean on = ClickConfig.noise && file != null && !ClickSoundsClient.recording
            && (ClickConfig.mouseEnabled || ClickConfig.keyboardEnabled);
        AudioEngine.setLoopGain(on ? ClickConfig.noiseVolume * ClickSoundsClient.MOUSE.normGain() : 0f);
    }

    /** Removes DC and crossfades the end into the start, so the loop has no seam or click. */
    public static float[] seamless(float[] in) {
        if (in.length < 2048) return in;
        double mean = 0;
        for (float v : in) mean += v;
        mean /= in.length;
        int fade = Math.min((int) (AudioEngine.RATE * 0.25f), in.length / 4);
        int n = in.length - fade;
        float[] out = new float[n];
        for (int i = 0; i < n; i++) out[i] = (float) (in[i] - mean);
        for (int i = 0; i < fade; i++) {
            double t = (i + 0.5) / fade;
            // equal-power crossfade: the tail fades out over the head fading in
            out[i] = (float) ((in[i] - mean) * Math.sin(t * Math.PI / 2) + (in[n + i] - mean) * Math.cos(t * Math.PI / 2));
        }
        return out;
    }
}
