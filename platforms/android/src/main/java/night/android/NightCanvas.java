package night.android;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;

public final class NightCanvas {
    private static final int[][] FACES = {
        {0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7},
        {1, 5, 6, 2}, {3, 2, 6, 7}, {4, 5, 1, 0}
    };
    private static final float[] FACE_SHADE = {1.0f, 0.65f, 0.78f, 0.88f, 1.15f, 0.5f};

    private final Canvas canvas;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint bitmapPaint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final float width;
    private final float height;
    private final float focalLength;
    private final float[] right = new float[3];
    private final float[] up = new float[3];
    private final float[] forward = new float[3];
    private final float[] eye = {3.0f, 2.5f, 4.0f};

    NightCanvas(Canvas canvas, int width, int height) {
        this.canvas = canvas;
        this.width = width;
        this.height = height;
        this.focalLength = height * 0.9f;

        float[] target = {0.0f, 0.4f, 0.0f};
        normalize(new float[] {
            target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]
        }, forward);
        cross(forward, new float[] {0.0f, 1.0f, 0.0f}, right);
        normalize(right, right);
        cross(right, forward, up);
    }

    public void clear(int color) {
        canvas.drawColor(color);
    }

    public void drawRect(float x, float y, float width, float height, int color) {
        paint.setColor(color);
        paint.setStyle(Paint.Style.FILL);
        canvas.drawRect(x, y, x + width, y + height, paint);
    }

    public void drawRoundRect(float x, float y, float width, float height,
                              float radius, int color) {
        paint.setColor(color);
        paint.setStyle(Paint.Style.FILL);
        canvas.drawRoundRect(new RectF(x, y, x + width, y + height),
                             radius, radius, paint);
    }

    public void drawCircle(float x, float y, float radius, int color) {
        paint.setColor(color);
        paint.setStyle(Paint.Style.FILL);
        canvas.drawCircle(x, y, radius, paint);
    }

    public void drawLine(float x0, float y0, float x1, float y1, int color, float thickness) {
        paint.setColor(color);
        paint.setStrokeWidth(thickness);
        paint.setStyle(Paint.Style.STROKE);
        canvas.drawLine(x0, y0, x1, y1, paint);
        paint.setStyle(Paint.Style.FILL);
    }

    public void drawText(String text, float x, float y, float size, int color) {
        paint.setColor(color);
        paint.setTextSize(size);
        paint.setStyle(Paint.Style.FILL);
        canvas.drawText(text, x, y, paint);
    }

    public void drawImage(String assetPath, float x, float y, float width, float height) {
        Bitmap bitmap = NightAssets.loadBitmap(assetPath);
        canvas.drawBitmap(bitmap, null, new RectF(x, y, x + width, y + height), bitmapPaint);
    }

    public void drawGrid(int halfExtent, float step, int color) {
        float extent = halfExtent * step;
        for (int i = -halfExtent; i <= halfExtent; i++) {
            float position = i * step;
            drawWorldLine(position, 0.0f, -extent, position, 0.0f, extent, color);
            drawWorldLine(-extent, 0.0f, position, extent, 0.0f, position, color);
        }
    }

    public void drawCube(float x, float y, float z, float rotationY, int color) {
        float[][] vertices = {
            {-0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, 0.5f},
            {0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f},
            {-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f},
            {0.5f, 0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f}
        };
        float[][] screen = new float[8][3];
        float cosine = (float) Math.cos(rotationY);
        float sine = (float) Math.sin(rotationY);
        for (int i = 0; i < vertices.length; i++) {
            float vx = vertices[i][0] * cosine + vertices[i][2] * sine + x;
            float vz = -vertices[i][0] * sine + vertices[i][2] * cosine + z;
            float vy = vertices[i][1] + y;
            if (!project(vx, vy, vz, screen[i])) {
                return;
            }
        }

        Integer[] order = {0, 1, 2, 3, 4, 5};
        float[] faceDepth = new float[FACES.length];
        for (int face = 0; face < FACES.length; face++) {
            for (int vertex : FACES[face]) {
                faceDepth[face] += screen[vertex][2] * 0.25f;
            }
        }
        java.util.Arrays.sort(order, (a, b) -> Float.compare(faceDepth[b], faceDepth[a]));

        for (int face : order) {
            Path path = new Path();
            int first = FACES[face][0];
            path.moveTo(screen[first][0], screen[first][1]);
            for (int i = 1; i < 4; i++) {
                int vertex = FACES[face][i];
                path.lineTo(screen[vertex][0], screen[vertex][1]);
            }
            path.close();
            paint.setColor(shade(color, FACE_SHADE[face]));
            paint.setStyle(Paint.Style.FILL);
            canvas.drawPath(path, paint);
        }
    }

    private void drawWorldLine(float x0, float y0, float z0,
                               float x1, float y1, float z1, int color) {
        float[] start = new float[3];
        float[] end = new float[3];
        if (project(x0, y0, z0, start) && project(x1, y1, z1, end)) {
            drawLine(start[0], start[1], end[0], end[1], color, 1.0f);
        }
    }

    private boolean project(float x, float y, float z, float[] out) {
        float dx = x - eye[0];
        float dy = y - eye[1];
        float dz = z - eye[2];
        float depth = dx * forward[0] + dy * forward[1] + dz * forward[2];
        if (depth <= 0.1f) {
            return false;
        }
        float horizontal = dx * right[0] + dy * right[1] + dz * right[2];
        float vertical = dx * up[0] + dy * up[1] + dz * up[2];
        out[0] = width * 0.5f + horizontal * focalLength / depth;
        out[1] = height * 0.55f - vertical * focalLength / depth;
        out[2] = depth;
        return true;
    }

    private static int shade(int color, float factor) {
        int alpha = color >>> 24;
        int red = Math.min(255, Math.round(((color >>> 16) & 255) * factor));
        int green = Math.min(255, Math.round(((color >>> 8) & 255) * factor));
        int blue = Math.min(255, Math.round((color & 255) * factor));
        return (alpha << 24) | (red << 16) | (green << 8) | blue;
    }

    private static void normalize(float[] value, float[] result) {
        float length = (float) Math.sqrt(value[0] * value[0] +
                                         value[1] * value[1] +
                                         value[2] * value[2]);
        if (length == 0.0f) {
            result[0] = result[1] = result[2] = 0.0f;
            return;
        }
        result[0] = value[0] / length;
        result[1] = value[1] / length;
        result[2] = value[2] / length;
    }

    private static void cross(float[] a, float[] b, float[] result) {
        result[0] = a[1] * b[2] - a[2] * b[1];
        result[1] = a[2] * b[0] - a[0] * b[2];
        result[2] = a[0] * b[1] - a[1] * b[0];
    }
}
