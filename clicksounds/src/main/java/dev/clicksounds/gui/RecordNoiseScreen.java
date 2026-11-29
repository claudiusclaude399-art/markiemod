package dev.clicksounds.gui;

import dev.clicksounds.ClickConfig;
import dev.clicksounds.ClickSoundsClient;
import dev.clicksounds.audio.AudioEngine;
import dev.clicksounds.audio.MicRecorder;
import dev.clicksounds.audio.Noise;
import dev.clicksounds.audio.Wav;
import net.minecraft.client.gui.DrawContext;
import net.minecraft.client.gui.screen.Screen;
import net.minecraft.client.gui.widget.ButtonWidget;
import net.minecraft.client.input.KeyInput;
import net.minecraft.text.Text;
import org.lwjgl.glfw.GLFW;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Locale;

import static dev.clicksounds.gui.ClickSoundsScreen.*;

/** Records a few seconds of room / mic hiss and saves it as the mouse pack's noise.wav. */
public class RecordNoiseScreen extends Screen {
    private static final float SECONDS = 6f, SETTLE = 0.4f;

    private final Screen parent;
    private MicRecorder mic;
    private String error;
    private long startFrame = -1;
    private final LiveScope scope = new LiveScope(3f);
    private String status = "";
    private int statusColor = GRAY;

    public RecordNoiseScreen(Screen parent) {
        super(Text.literal("Record background noise"));
        this.parent = parent;
    }

    @Override
    protected void init() {
        if (mic == null && error == null) {
            MicRecorder m = new MicRecorder();
            String err = m.start(ClickConfig.micDevice);
            if (err == null) mic = m; else error = err;
        }
        ClickSoundsClient.recording = mic != null;
        addDrawableChild(ButtonWidget.builder(Text.literal(mic == null ? "Back" : "Cancel"), b -> close())
            .dimensions(this.width / 2 - 100, this.height / 2 + 64, 200, 20).build());
    }

    @Override
    public void tick() {
        if (mic == null) return;
        if (mic.error() != null) {
            error = mic.error();
            stop();
            clearAndInit();
            return;
        }
        float rate = mic.rate();
        long now = mic.now();
        if (startFrame < 0) {
            if (now > rate * SETTLE) startFrame = now; // skip the mic switching on
            return;
        }
        if (now - startFrame < rate * SECONDS) return;
        float[] raw = mic.extract(startFrame, (int) (rate * SECONDS));
        stop();
        save(Wav.resample(raw, rate, AudioEngine.RATE));
    }

    private void save(float[] data) {
        String pack = ClickSoundsClient.MOUSE.pack();
        try {
            Path target = Noise.target(pack);
            Files.createDirectories(target.getParent());
            Wav.write(target, data, AudioEngine.RATE);
            ClickConfig.noise = true;
            ClickConfig.save();
            Noise.reload();
            if (parent instanceof SoundOptionsScreen) client.setScreen(new SoundOptionsScreen(((SoundOptionsScreen) parent).parent()));
            else close();
        } catch (Exception e) {
            ClickSoundsClient.LOG.error("Saving noise failed", e);
            status = "Couldn't save: " + e.getMessage();
            statusColor = RED;
            clearAndInit();
        }
    }

    @Override
    public boolean keyPressed(KeyInput input) {
        if (input.key() == GLFW.GLFW_KEY_ESCAPE) {
            close();
            return true;
        }
        return true;
    }

    @Override
    public void render(DrawContext ctx, int mouseX, int mouseY, float delta) {
        super.render(ctx, mouseX, mouseY, delta);
        int cx = this.width / 2, y = this.height / 2 - 70;
        Theme.title(ctx, this.textRenderer, this.title.getString(), cx, y);
        if (mic != null) Theme.rec(ctx, this.textRenderer, 8, 8);
        if (mic == null) {
            ctx.drawCenteredTextWithShadow(this.textRenderer, error == null ? status : error, cx, y + 30, RED);
            return;
        }
        ctx.drawCenteredTextWithShadow(this.textRenderer, "Stay quiet: don't click or type, just let the mic hear the room", cx, y + 14, GRAY);
        float rate = mic.rate();
        float left = startFrame < 0 ? SECONDS : Math.max(0f, SECONDS - (mic.now() - startFrame) / rate);
        ctx.drawCenteredTextWithShadow(this.textRenderer, String.format(Locale.ROOT, "%.1f s", left), cx, y + 30, YELLOW);
        int w = Math.min(300, this.width - 20);
        scope.draw(ctx, this.textRenderer, mic, cx - w / 2, y + 44, w, 44);
        // progress bar
        int bw = w, bx = cx - w / 2, by = y + 96;
        ctx.fill(bx, by, bx + bw, by + 4, 0xFF222222);
        ctx.fill(bx, by, bx + (int) (bw * (1f - left / SECONDS)), by + 4, GREEN);
        ctx.drawCenteredTextWithShadow(this.textRenderer, "Saved as the noise of mouse pack '" + ClickSoundsClient.MOUSE.pack() + "'",
            cx, y + 106, DARK_GRAY);
    }

    private void stop() {
        if (mic != null) mic.stop();
        mic = null;
        ClickSoundsClient.recording = false;
    }

    @Override
    public void removed() {
        stop();
    }

    @Override
    public void close() {
        if (this.client != null) this.client.setScreen(parent);
    }
}
