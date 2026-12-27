package com.bonano.krace2001;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.os.Bundle;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.util.Arrays;

public class MainActivity extends Activity implements SurfaceHolder.Callback, Runnable {
    static {
        System.loadLibrary("krace2001");
    }

    private static final int BEZEL_W = 1280;
    private static final int BEZEL_H = 720;
    private static final int GAME_W = 248;
    private static final int GAME_H = 208;
    private static final int GAME_X = 268;
    private static final int GAME_Y = 88;
    private static final int GAME_SCALE = 3;
    private static final int AUDIO_SAMPLES = 800;

    private static final int[][] BET_RECTS = {
        { 16,  87, 32, 16,  0}, { 48,  87, 32, 16,  1}, { 80,  87, 32, 16,  2}, {112,  87, 32, 16,  3}, {144,  87, 32, 16,  4},
        { 16, 103, 32, 16,  5}, { 48, 103, 32, 16,  6}, { 80, 103, 32, 16,  7}, {112, 103, 32, 16,  8},
        { 16, 119, 32, 16,  9}, { 48, 119, 32, 16, 10}, { 80, 119, 32, 16, 11},
        { 16, 135, 32, 16, 12}, { 48, 135, 32, 16, 13},
        { 16, 151, 32, 16, 14}
    };

    private static final int[][] UI_BTNS = {
        { 1036, 108, 222, 230 }, // 0: START RACE (Right thumb, huge red button)
        {   22, 108, 222, 160 }, // 1: COIN IN    (Left thumb, huge green button)
        {   22, 296, 222, 150 }, // 2: KEY OUT    (Left thumb, big cyan button)
        { 1036, 366, 222, 160 }, // 3: NEW ODDS   (Right thumb, big gold button)
        {   22, 474, 222, 100 }  // 4: SAVE       (Left thumb, purple save button)
    };

    private native boolean nativeInit(byte[] expData, byte[] nvramData);
    private native boolean nativeStep(boolean[] bets, boolean start, boolean coin, boolean keyout, int[] outArgb, short[] outPcm);
    private native byte[] nativeGetNvram();
    private native void nativeDestroy();

    private SurfaceView surfaceView;
    private SurfaceHolder surfaceHolder;
    private volatile boolean running = false;
    private Thread emuThread;

    private Bitmap bezelBmp;
    private Bitmap gameBmp;
    private final int[] gamePixels = new int[GAME_W * GAME_H];
    private final short[] audioPcm = new short[AUDIO_SAMPLES * 2];
    private AudioTrack audioTrack;

    private final Rect vpRect = new Rect(0, 0, BEZEL_W, BEZEL_H);
    private final Object inputLock = new Object();
    private final int[] betTimers = new int[15];
    private int startTimer = 0;
    private int keyoutTimer = 0;
    private int coinQueue = 0;
    private int coinCooldown = 0;
    private int flashUiBtn = -1;
    private int flashUiTimer = 0;
    private int flashBetIdx = -1;
    private int flashBetTimer = 0;
    private byte[] lastSavedNvram = null;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        byte[] expData = readAsset("krace.exp");
        byte[] nvramData = loadSavedNvram();
        if (nvramData == null) {
            nvramData = readAsset("KRACE.DAT");
        }
        if (expData == null || !nativeInit(expData, nvramData)) {
            finish();
            return;
        }

        try (InputStream is = getAssets().open("bezel.png")) {
            bezelBmp = BitmapFactory.decodeStream(is);
        } catch (Exception ignored) {}
        gameBmp = Bitmap.createBitmap(GAME_W, GAME_H, Bitmap.Config.ARGB_8888);

        surfaceView = new SurfaceView(this) {
            @Override
            public boolean onTouchEvent(MotionEvent ev) {
                int action = ev.getActionMasked();
                if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
                    int idx = ev.getActionIndex();
                    handleTouch(ev.getX(idx), ev.getY(idx));
                }
                return true;
            }
        };
        surfaceHolder = surfaceView.getHolder();
        surfaceHolder.addCallback(this);
        setContentView(surfaceView);
        hideSystemUI();
    }

    private void hideSystemUI() {
        getWindow().getDecorView().setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
        );
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemUI();
    }

    private void updateViewport(int w, int h) {
        if (w <= 0 || h <= 0) return;
        double target = (double) BEZEL_W / (double) BEZEL_H;
        double cur = (double) w / (double) h;
        int vw, vh;
        if (cur > target) {
            vh = h;
            vw = (int) Math.round(vh * target);
        } else {
            vw = w;
            vh = (int) Math.round(vw / target);
        }
        int vx = (w - vw) / 2;
        int vy = (h - vh) / 2;
        vpRect.set(vx, vy, vx + vw, vy + vh);
    }

    private void handleTouch(float mx, float my) {
        int vw = vpRect.width();
        int vh = vpRect.height();
        if (vw <= 0 || vh <= 0) return;
        if (mx < vpRect.left || mx >= vpRect.right || my < vpRect.top || my >= vpRect.bottom) return;

        int bx = (int) (((mx - vpRect.left) * BEZEL_W) / vw);
        int by = (int) (((my - vpRect.top) * BEZEL_H) / vh);

        synchronized (inputLock) {
            for (int i = 0; i < UI_BTNS.length; i++) {
                int[] r = UI_BTNS[i];
                if (bx >= r[0] && bx < r[0] + r[2] && by >= r[1] && by < r[1] + r[3]) {
                    flashUiBtn = i;
                    flashUiTimer = 8;
                    if (i == 0 || i == 3) startTimer = 5;
                    else if (i == 1) { if (coinQueue < 20) coinQueue++; }
                    else if (i == 2) keyoutTimer = 6;
                    else if (i == 4) saveNvramNow();
                    return;
                }
            }
            if (bx >= GAME_X && bx < GAME_X + GAME_W * GAME_SCALE
                    && by >= GAME_Y && by < GAME_Y + GAME_H * GAME_SCALE) {
                int gx = (bx - GAME_X) / GAME_SCALE;
                int gy = (by - GAME_Y) / GAME_SCALE;
                for (int i = 0; i < BET_RECTS.length; i++) {
                    int[] r = BET_RECTS[i];
                    if (gx >= r[0] && gx < r[0] + r[2] && gy >= r[1] && gy < r[1] + r[3]) {
                        betTimers[r[4]] = 5;
                        flashBetIdx = i;
                        flashBetTimer = 8;
                        return;
                    }
                }
            }
        }
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        updateViewport(surfaceView.getWidth(), surfaceView.getHeight());
        startEmu();
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        updateViewport(width, height);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        stopEmu();
    }

    private void startEmu() {
        if (running) return;
        int minBuf = AudioTrack.getMinBufferSize(48000, AudioFormat.CHANNEL_OUT_STEREO, AudioFormat.ENCODING_PCM_16BIT);
        int bufSize = Math.max(minBuf, AUDIO_SAMPLES * 2 * 2 * 4);
        audioTrack = new AudioTrack.Builder()
            .setAudioAttributes(new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_GAME)
                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                .build())
            .setAudioFormat(new AudioFormat.Builder()
                .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                .setSampleRate(48000)
                .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                .build())
            .setBufferSizeInBytes(bufSize)
            .setTransferMode(AudioTrack.MODE_STREAM)
            .build();
        audioTrack.play();

        running = true;
        emuThread = new Thread(this, "KRaceEmu");
        emuThread.start();
    }

    private void stopEmu() {
        running = false;
        if (emuThread != null) {
            try { emuThread.join(500); } catch (InterruptedException ignored) {}
            emuThread = null;
        }
        if (audioTrack != null) {
            try { audioTrack.stop(); audioTrack.release(); } catch (Exception ignored) {}
            audioTrack = null;
        }
        saveNvramNow();
    }

    @Override
    public void run() {
        Paint bezelPaint = new Paint(Paint.FILTER_BITMAP_FLAG);
        Paint gamePaint = new Paint();
        gamePaint.setFilterBitmap(false);
        Paint hiFill = new Paint();
        hiFill.setStyle(Paint.Style.FILL);
        hiFill.setColor(Color.argb(100, 255, 225, 80));
        Paint hiStroke = new Paint();
        hiStroke.setStyle(Paint.Style.STROKE);
        hiStroke.setStrokeWidth(4f);
        hiStroke.setColor(Color.rgb(255, 215, 0));

        boolean[] bets = new boolean[15];
        long frameNs = 16_666_667L;
        long nextTick = System.nanoTime();
        int frameCount = 0;

        while (running) {
            boolean start = false, coin = false, keyout = false;
            int drawUi = -1, drawBet = -1;
            synchronized (inputLock) {
                for (int i = 0; i < 15; i++) {
                    if (betTimers[i] > 0) {
                        bets[i] = true;
                        betTimers[i]--;
                    } else {
                        bets[i] = false;
                    }
                }
                if (startTimer > 0) { start = true; startTimer--; }
                if (keyoutTimer > 0) { keyout = true; keyoutTimer--; }
                if (coinCooldown > 0) {
                    coinCooldown--;
                } else if (coinQueue > 0) {
                    coin = true;
                    coinQueue--;
                    coinCooldown = 6;
                }
                if (flashUiTimer > 0) { drawUi = flashUiBtn; flashUiTimer--; }
                if (flashBetTimer > 0) { drawBet = flashBetIdx; flashBetTimer--; }
            }

            boolean gridVisible = nativeStep(bets, start, coin, keyout, gamePixels, audioPcm);
            if (audioTrack != null) {
                audioTrack.write(audioPcm, 0, audioPcm.length, AudioTrack.WRITE_NON_BLOCKING);
            }
            gameBmp.setPixels(gamePixels, 0, GAME_W, 0, 0, GAME_W, GAME_H);

            Canvas c = surfaceHolder.lockCanvas();
            if (c != null) {
                try {
                    c.drawColor(Color.BLACK);
                    if (bezelBmp != null) {
                        c.drawBitmap(bezelBmp, null, vpRect, bezelPaint);
                    }
                    float sx = (float) vpRect.width() / BEZEL_W;
                    float sy = (float) vpRect.height() / BEZEL_H;
                    Rect dstGame = new Rect(
                        vpRect.left + Math.round(GAME_X * sx),
                        vpRect.top + Math.round(GAME_Y * sy),
                        vpRect.left + Math.round((GAME_X + GAME_W * GAME_SCALE) * sx),
                        vpRect.top + Math.round((GAME_Y + GAME_H * GAME_SCALE) * sy)
                    );
                    c.drawBitmap(gameBmp, null, dstGame, gamePaint);

                    if (drawBet >= 0 && gridVisible) {
                        int[] r = BET_RECTS[drawBet];
                        float rx = vpRect.left + (GAME_X + r[0] * GAME_SCALE) * sx;
                        float ry = vpRect.top + (GAME_Y + r[1] * GAME_SCALE) * sy;
                        float rw = r[2] * GAME_SCALE * sx;
                        float rh = r[3] * GAME_SCALE * sy;
                        c.drawRect(rx, ry, rx + rw, ry + rh, hiFill);
                        c.drawRect(rx, ry, rx + rw, ry + rh, hiStroke);
                    }
                    if (drawUi >= 0) {
                        int[] r = UI_BTNS[drawUi];
                        float rx = vpRect.left + r[0] * sx;
                        float ry = vpRect.top + r[1] * sy;
                        float rw = r[2] * sx;
                        float rh = r[3] * sy;
                        c.drawRect(rx, ry, rx + rw, ry + rh, hiFill);
                        c.drawRect(rx, ry, rx + rw, ry + rh, hiStroke);
                    }
                } finally {
                    surfaceHolder.unlockCanvasAndPost(c);
                }
            }

            frameCount++;
            if ((frameCount % 300) == 0) {
                saveNvramNow();
            }

            nextTick += frameNs;
            long sleepMs = (nextTick - System.nanoTime()) / 1_000_000L;
            if (sleepMs > 0) {
                try { Thread.sleep(sleepMs); } catch (InterruptedException ignored) {}
            } else {
                nextTick = System.nanoTime();
            }
        }
    }

    private byte[] readAsset(String name) {
        try (InputStream is = getAssets().open(name)) {
            ByteArrayOutputStream bos = new ByteArrayOutputStream();
            byte[] buf = new byte[8192];
            int n;
            while ((n = is.read(buf)) > 0) bos.write(buf, 0, n);
            return bos.toByteArray();
        } catch (Exception e) {
            return null;
        }
    }

    private byte[] loadSavedNvram() {
        File f = new File(getFilesDir(), "KRACE.DAT");
        if (!f.exists() || f.length() != 0x800) return null;
        try (FileInputStream fis = new FileInputStream(f)) {
            byte[] data = new byte[0x800];
            int rd = fis.read(data);
            return (rd == 0x800) ? data : null;
        } catch (Exception e) {
            return null;
        }
    }

    private void saveNvramNow() {
        byte[] data = nativeGetNvram();
        if (data == null || data.length != 0x800) return;
        if (lastSavedNvram != null && Arrays.equals(data, lastSavedNvram)) return;
        try (FileOutputStream fos = new FileOutputStream(new File(getFilesDir(), "KRACE.DAT"))) {
            fos.write(data);
            lastSavedNvram = data;
        } catch (Exception ignored) {}
    }

    @Override
    protected void onPause() {
        super.onPause();
        saveNvramNow();
    }

    @Override
    protected void onDestroy() {
        stopEmu();
        nativeDestroy();
        super.onDestroy();
    }
}
