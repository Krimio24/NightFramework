package night.android;

import android.media.AudioAttributes;
import android.media.MediaDataSource;
import android.media.MediaPlayer;
import android.util.Log;

import java.io.IOException;
import java.lang.reflect.Method;

public final class NightMusicHaptics {
    private static final String TAG = "NightMusicHaptics";

    private final String assetPath;
    private MediaPlayer player;
    private Object hapticGenerator;
    private String status = "Loading song and checking system haptics";
    private boolean prepared;
    private boolean shouldPlay;

    public NightMusicHaptics(String assetPath) {
        if (assetPath == null || assetPath.isEmpty()) {
            throw new IllegalArgumentException("Music asset path must not be empty.");
        }
        this.assetPath = assetPath;
    }

    public synchronized void start() {
        if (player != null) {
            resume();
            return;
        }

        shouldPlay = true;
        final MediaPlayer newPlayer = new MediaPlayer();
        player = newPlayer;
        try {
            newPlayer.setAudioAttributes(new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_MEDIA)
                .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                .build());
            newPlayer.setDataSource(new ByteArrayDataSource(NightAssets.read(assetPath)));
            newPlayer.setLooping(true);
            newPlayer.setOnPreparedListener(preparedPlayer -> {
                synchronized (NightMusicHaptics.this) {
                    if (player != preparedPlayer) return;
                    prepared = true;
                    attachSystemHaptics(preparedPlayer);
                    if (shouldPlay) preparedPlayer.start();
                }
            });
            newPlayer.setOnErrorListener((failedPlayer, what, extra) -> {
                synchronized (NightMusicHaptics.this) {
                    status = "Song playback failed (" + what + ", " + extra + ")";
                    release();
                }
                Log.e(TAG, status);
                return true;
            });
            newPlayer.prepareAsync();
        } catch (IllegalArgumentException exception) {
            status = "Could not load song: " + exception.getMessage();
            release();
            Log.e(TAG, status, exception);
        }
    }

    public synchronized void toggle() {
        if (player == null) {
            start();
        } else if (!prepared) {
            shouldPlay = !shouldPlay;
            status = shouldPlay ? "Loading song" : "Song will stay paused";
        } else if (player.isPlaying()) {
            player.pause();
            status = "Music paused";
        } else {
            resume();
        }
    }

    public synchronized void pause() {
        shouldPlay = false;
        if (prepared && player != null && player.isPlaying()) {
            player.pause();
        }
    }

    public synchronized void resume() {
        shouldPlay = true;
        if (!prepared) return;
        if (player != null && !player.isPlaying()) {
            try {
                player.start();
            } catch (IllegalStateException exception) {
                status = "Song is not ready to resume";
                Log.e(TAG, status, exception);
            }
        }
    }

    public synchronized void stop() {
        release();
        status = "Music stopped";
    }

    public synchronized boolean isPlaying() {
        return prepared && player != null && player.isPlaying();
    }

    public synchronized String getStatus() {
        return status;
    }

    private void attachSystemHaptics(MediaPlayer preparedPlayer) {
        try {
            Class<?> generatorClass =
                Class.forName("android.media.audiofx.HapticGenerator");
            Method isAvailable = generatorClass.getMethod("isAvailable");
            if (!((Boolean)isAvailable.invoke(null))) {
                status = "Playing; system music haptics are unavailable";
                return;
            }
            Method create = generatorClass.getMethod("create", int.class);
            hapticGenerator = create.invoke(null, preparedPlayer.getAudioSessionId());
            if (hapticGenerator == null) {
                status = "Playing; system could not create haptics";
                return;
            }
            int result = (Integer)generatorClass
                .getMethod("setEnabled", boolean.class)
                .invoke(hapticGenerator, true);
            status = result == 0
                ? "Playing with system-generated music haptics"
                : "Playing; system haptics could not be enabled";
        } catch (ReflectiveOperationException | ClassCastException exception) {
            status = "Playing; system music haptics are unavailable";
            Log.i(TAG, status, exception);
        }
    }

    private void release() {
        if (hapticGenerator != null) {
            try {
                hapticGenerator.getClass().getMethod("release").invoke(hapticGenerator);
            } catch (ReflectiveOperationException exception) {
                Log.e(TAG, "Could not release the haptic generator", exception);
            }
            hapticGenerator = null;
        }
        if (player != null) {
            player.setOnPreparedListener(null);
            player.setOnErrorListener(null);
            player.release();
            player = null;
        }
        prepared = false;
        shouldPlay = false;
    }

    private static final class ByteArrayDataSource extends MediaDataSource {
        private final byte[] data;

        ByteArrayDataSource(byte[] data) {
            this.data = data;
        }

        @Override
        public int readAt(long position, byte[] buffer, int offset, int size)
                throws IOException {
            if (position < 0 || offset < 0 || size < 0 || offset > buffer.length - size) {
                throw new IOException("Invalid media read range.");
            }
            if (position >= data.length) return -1;
            int count = (int)Math.min(size, data.length - position);
            System.arraycopy(data, (int)position, buffer, offset, count);
            return count;
        }

        @Override
        public long getSize() {
            return data.length;
        }

        @Override
        public void close() {
        }
    }
}
