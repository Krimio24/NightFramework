package night.android;

import android.content.res.AssetManager;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.CharacterCodingException;
import java.nio.charset.CodingErrorAction;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

public final class NightAssets {
    private static final byte[] MAGIC = {
        'N', 'I', 'G', 'H', 'T', 'P', 'A', 'K'
    };
    private static Map<String, byte[]> assets = new HashMap<>();
    private static final Map<String, Bitmap> bitmaps = new HashMap<>();

    private NightAssets() {
    }

    public static synchronized void load(AssetManager assetManager) throws IOException {
        byte[] archive;
        try (InputStream input = assetManager.open("assets.pak");
             ByteArrayOutputStream output = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[8192];
            int count;
            while ((count = input.read(buffer)) != -1) {
                output.write(buffer, 0, count);
            }
            archive = output.toByteArray();
        }

        Map<String, byte[]> loadedAssets = parse(archive);
        assets = loadedAssets;
        bitmaps.clear();
    }

    public static synchronized byte[] read(String assetPath) {
        String path = normalizePath(assetPath);
        byte[] data = assets.get(path);
        if (data == null) {
            throw new IllegalArgumentException("Asset was not found: " + path);
        }
        return data.clone();
    }

    public static synchronized Bitmap loadBitmap(String assetPath) {
        String path = normalizePath(assetPath);
        Bitmap cached = bitmaps.get(path);
        if (cached != null) {
            return cached;
        }
        byte[] data = assets.get(path);
        if (data == null) {
            throw new IllegalArgumentException("Asset was not found: " + path);
        }
        Bitmap bitmap = BitmapFactory.decodeByteArray(data, 0, data.length);
        if (bitmap == null) {
            throw new IllegalArgumentException("Asset is not a supported image: " + path);
        }
        bitmaps.put(path, bitmap);
        return bitmap;
    }

    private static Map<String, byte[]> parse(byte[] archive) throws IOException {
        if (archive.length < 16) {
            throw new IOException("Asset pack is truncated.");
        }
        ByteBuffer data = ByteBuffer.wrap(archive).order(ByteOrder.LITTLE_ENDIAN);
        for (int i = 0; i < MAGIC.length; i++) {
            if (data.get(i) != MAGIC[i]) {
                throw new IOException("Asset pack has an invalid signature.");
            }
        }
        if (data.getInt(8) != 1) {
            throw new IOException("Asset pack version is unsupported.");
        }

        long count = Integer.toUnsignedLong(data.getInt(12));
        if (count > (archive.length - 16L) / 10L) {
            throw new IOException("Asset pack contains an invalid entry count.");
        }
        int offset = 16;
        Map<String, byte[]> loadedAssets = new HashMap<>();
        Set<String> normalizedNames = new HashSet<>();
        for (long i = 0; i < count; i++) {
            if (archive.length - offset < 10) {
                throw new IOException("Asset pack entry is truncated.");
            }
            int nameLength = Short.toUnsignedInt(data.getShort(offset));
            long assetLength = data.getLong(offset + 2);
            offset += 10;
            if (nameLength == 0 || assetLength < 0 || assetLength > Integer.MAX_VALUE ||
                nameLength > archive.length - offset ||
                assetLength > archive.length - offset - nameLength) {
                throw new IOException("Asset pack entry has invalid lengths.");
            }

            String name = decodeName(archive, offset, nameLength);
            String path;
            try {
                path = normalizePath(name);
            } catch (IllegalArgumentException exception) {
                throw new IOException("Asset pack contains an invalid path.", exception);
            }
            if (!normalizedNames.add(path.toLowerCase(Locale.ROOT))) {
                throw new IOException("Asset pack contains duplicate paths: " + path);
            }
            offset += nameLength;
            int length = (int) assetLength;
            loadedAssets.put(path, Arrays.copyOfRange(archive, offset, offset + length));
            offset += length;
        }
        if (offset != archive.length) {
            throw new IOException("Asset pack contains trailing data.");
        }
        return loadedAssets;
    }

    private static String decodeName(byte[] archive, int offset, int length) throws IOException {
        try {
            return StandardCharsets.UTF_8.newDecoder()
                .onMalformedInput(CodingErrorAction.REPORT)
                .onUnmappableCharacter(CodingErrorAction.REPORT)
                .decode(ByteBuffer.wrap(archive, offset, length))
                .toString();
        } catch (CharacterCodingException exception) {
            throw new IOException("Asset path is not valid UTF-8.", exception);
        }
    }

    private static String normalizePath(String assetPath) {
        if (assetPath == null || assetPath.isEmpty()) {
            throw new IllegalArgumentException("Asset path must not be empty.");
        }
        String path = assetPath.replace('\\', '/');
        if (path.startsWith("/") || path.indexOf(':') >= 0) {
            throw new IllegalArgumentException("Asset path must be relative: " + assetPath);
        }
        for (String segment : path.split("/", -1)) {
            if (segment.isEmpty() || segment.equals(".") || segment.equals("..")) {
                throw new IllegalArgumentException("Asset path is invalid: " + assetPath);
            }
        }
        return path;
    }
}
