package com.anydoll.desk3d.engine;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.ImageFormat;
import android.graphics.PointF;
import android.graphics.Rect;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.CaptureResult;
import android.hardware.camera2.TotalCaptureResult;
import android.hardware.camera2.params.Face;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.FaceDetector;
import android.media.Image;
import android.media.ImageReader;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Size;

import java.nio.ByteBuffer;
import java.util.Collections;

/**
 * Dual-Engine Zero-Dependency Front-Camera Real-Time Face/Eye Gaze Tracker (v3.9.57):
 * 1) Primary: Android Camera2 hardware ISP face detection (STATISTICS_FACE_DETECT_MODE_SIMPLE / FULL).
 * 2) Automatic Fallback: Built-in Android {@link FaceDetector} running at ~10 Hz on an upright,
 *    selfie-mirrored 120x160 RGB_565 bitmap sampled from the YUV_420_888 luma plane whenever
 *    hardware ISP does not emit faces (common on Honor MagicOS / Qualcomm / MediaTek front sensors).
 *
 * Output coordinates match the user's screen perspective:
 * - normX in [0, 1] (0 = screen left, 1 = screen right) -> yawRad > 0 turns character toward screen right.
 * - normY in [0, 1] (0 = screen top,  1 = screen bottom) -> pitchRad > 0 turns character toward screen top.
 */
public final class FrontCameraEyeTracker {
    public interface GazeListener {
        void onGaze(float yawRad, float pitchRad);
    }

    public interface StatusListener {
        void onStatus(String modeTag, boolean faceFound, float normX, float normY, float yawRad, float pitchRad);
    }

    private static final int SW_W = 120;
    private static final int SW_H = 160;

    private final Context ctx;
    private final GazeListener listener;
    private volatile StatusListener statusListener;

    private HandlerThread bgThread;
    private Handler bgHandler;
    private CameraDevice cameraDevice;
    private CameraCaptureSession captureSession;
    private ImageReader imageReader;
    private Rect sensorArray;
    private int sensorOrientation = 270;
    private int faceDetectMode = CaptureRequest.STATISTICS_FACE_DETECT_MODE_OFF;
    private boolean supportsContinuousAf = false;
    private volatile boolean running = false;

    private float smoothYaw = 0f;
    private float smoothPitch = 0f;
    private float smoothNormX = 0.5f;
    private float smoothNormY = 0.5f;
    private volatile long lastHwFaceMs = 0L;
    private volatile long lastAnyFaceMs = 0L;
    private long lastSwRunMs = 0L;
    private long lastStatusEmitMs = 0L;

    /* Reusable buffers for zero-allocation software fallback */
    private Bitmap swBitmap;
    private int[] swPixels;
    private FaceDetector swDetector;
    private final FaceDetector.Face[] swFaces = new FaceDetector.Face[1];
    private final PointF swMid = new PointF();

    public FrontCameraEyeTracker(Context ctx, GazeListener listener) {
        this.ctx = ctx.getApplicationContext();
        this.listener = listener;
    }

    public void setStatusListener(StatusListener sl) {
        this.statusListener = sl;
    }

    public boolean isRunning() {
        return running;
    }

    private static Size chooseSupportedYuvSize(CameraCharacteristics ch) {
        StreamConfigurationMap map = ch.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
        if (map == null) return new Size(640, 480);
        Size[] sizes = map.getOutputSizes(ImageFormat.YUV_420_888);
        if (sizes == null || sizes.length == 0) return new Size(640, 480);

        /* Prefer a reliable mainstream resolution near 640x480 (320x240 .. 800x600) */
        Size best = sizes[0];
        int bestScore = Integer.MAX_VALUE;
        for (Size s : sizes) {
            int w = s.getWidth(), h = s.getHeight();
            if (w < 240 || h < 180) continue;
            int areaDiff = Math.abs(w * h - 640 * 480);
            if (w > 960 || h > 720) areaDiff += 500_000;
            if (areaDiff < bestScore) {
                bestScore = areaDiff;
                best = s;
            }
        }
        return best;
    }

    @SuppressLint("MissingPermission")
    public boolean start() {
        if (running) return true;
        CameraManager mgr = (CameraManager) ctx.getSystemService(Context.CAMERA_SERVICE);
        if (mgr == null) return false;
        try {
            String frontId = null;
            CameraCharacteristics frontCh = null;
            for (String id : mgr.getCameraIdList()) {
                CameraCharacteristics ch = mgr.getCameraCharacteristics(id);
                Integer facing = ch.get(CameraCharacteristics.LENS_FACING);
                if (facing != null && facing == CameraCharacteristics.LENS_FACING_FRONT) {
                    frontId = id;
                    frontCh = ch;
                    sensorArray = ch.get(CameraCharacteristics.SENSOR_INFO_ACTIVE_ARRAY_SIZE);
                    Integer ori = ch.get(CameraCharacteristics.SENSOR_ORIENTATION);
                    if (ori != null) sensorOrientation = ori;

                    int[] modes = ch.get(CameraCharacteristics.STATISTICS_INFO_AVAILABLE_FACE_DETECT_MODES);
                    faceDetectMode = CaptureRequest.STATISTICS_FACE_DETECT_MODE_OFF;
                    if (modes != null) {
                        for (int m : modes) {
                            if (m == CaptureRequest.STATISTICS_FACE_DETECT_MODE_SIMPLE) {
                                faceDetectMode = m;
                            } else if (m == CaptureRequest.STATISTICS_FACE_DETECT_MODE_FULL
                                    && faceDetectMode == CaptureRequest.STATISTICS_FACE_DETECT_MODE_OFF) {
                                faceDetectMode = m;
                            }
                        }
                    }

                    supportsContinuousAf = false;
                    int[] afModes = ch.get(CameraCharacteristics.CONTROL_AF_AVAILABLE_MODES);
                    if (afModes != null) {
                        for (int af : afModes) {
                            if (af == CaptureRequest.CONTROL_AF_MODE_CONTINUOUS_VIDEO) {
                                supportsContinuousAf = true;
                                break;
                            }
                        }
                    }
                    break;
                }
            }
            if (frontId == null || frontCh == null) {
                emitStatus("NO_CAM", false);
                return false;
            }

            Size yuvSize = chooseSupportedYuvSize(frontCh);

            swBitmap = Bitmap.createBitmap(SW_W, SW_H, Bitmap.Config.RGB_565);
            swPixels = new int[SW_W * SW_H];
            swDetector = new FaceDetector(SW_W, SW_H, 1);

            bgThread = new HandlerThread("AnyDollEyeTrack");
            bgThread.start();
            bgHandler = new Handler(bgThread.getLooper());

            imageReader = ImageReader.newInstance(yuvSize.getWidth(), yuvSize.getHeight(), ImageFormat.YUV_420_888, 2);
            imageReader.setOnImageAvailableListener(reader -> {
                Image img = null;
                try {
                    img = reader.acquireLatestImage();
                    if (img != null && running) {
                        processSoftwareFallbackIfNeeded(img);
                    }
                } catch (Exception ignored) {
                } finally {
                    if (img != null) {
                        try { img.close(); } catch (Exception ignored) {}
                    }
                }
            }, bgHandler);

            running = true;
            lastHwFaceMs = 0L;
            lastAnyFaceMs = 0L;
            lastSwRunMs = 0L;
            emitStatus("OPENING", false);

            mgr.openCamera(frontId, new CameraDevice.StateCallback() {
                @Override
                public void onOpened(CameraDevice camera) {
                    if (!running) { camera.close(); return; }
                    cameraDevice = camera;
                    startSession();
                }

                @Override
                public void onDisconnected(CameraDevice camera) {
                    emitStatus("DISC", false);
                    stop();
                }

                @Override
                public void onError(CameraDevice camera, int error) {
                    emitStatus("ERR_" + error, false);
                    stop();
                }
            }, bgHandler);
            return true;
        } catch (Exception ex) {
            emitStatus("FAIL", false);
            stop();
            return false;
        }
    }

    private void startSession() {
        if (cameraDevice == null || imageReader == null || !running) return;
        try {
            CaptureRequest.Builder req = cameraDevice.createCaptureRequest(CameraDevice.TEMPLATE_PREVIEW);
            req.addTarget(imageReader.getSurface());
            req.set(CaptureRequest.CONTROL_MODE, CaptureRequest.CONTROL_MODE_AUTO);
            if (faceDetectMode != CaptureRequest.STATISTICS_FACE_DETECT_MODE_OFF) {
                req.set(CaptureRequest.STATISTICS_FACE_DETECT_MODE, faceDetectMode);
            }
            if (supportsContinuousAf) {
                req.set(CaptureRequest.CONTROL_AF_MODE, CaptureRequest.CONTROL_AF_MODE_CONTINUOUS_VIDEO);
            }

            cameraDevice.createCaptureSession(
                    Collections.singletonList(imageReader.getSurface()),
                    new CameraCaptureSession.StateCallback() {
                        @Override
                        public void onConfigured(CameraCaptureSession session) {
                            if (!running || cameraDevice == null) { session.close(); return; }
                            captureSession = session;
                            try {
                                session.setRepeatingRequest(req.build(), captureCallback, bgHandler);
                                emitStatus("SEARCH", false);
                            } catch (Exception ignored) {
                                emitStatus("REQ_ERR", false);
                                stop();
                            }
                        }

                        @Override
                        public void onConfigureFailed(CameraCaptureSession session) {
                            emitStatus("CFG_ERR", false);
                            stop();
                        }
                    }, bgHandler);
        } catch (Exception ignored) {
            emitStatus("SESS_ERR", false);
            stop();
        }
    }

    /** Software face-eye midpoint detection (~10 Hz) whenever hardware ISP hasn't reported a face recently. */
    private void processSoftwareFallbackIfNeeded(Image img) {
        long now = System.currentTimeMillis();
        if (now - lastHwFaceMs < 550L) return;       /* Hardware ISP is actively tracking */
        if (now - lastSwRunMs < 90L) return;         /* Throttle to ~11 Hz */
        lastSwRunMs = now;

        Image.Plane[] planes = img.getPlanes();
        if (planes == null || planes.length == 0 || swBitmap == null || swPixels == null || swDetector == null) return;

        int srcW = img.getWidth();
        int srcH = img.getHeight();
        if (srcW < 16 || srcH < 16) return;

        ByteBuffer yBuf = planes[0].getBuffer();
        int rowStride = planes[0].getRowStride();
        int pixelStride = planes[0].getPixelStride();
        int bufCap = yBuf.limit();

        /* Sample Y-plane into upright, selfie-mirrored portrait RGB_565 bitmap */
        for (int dy = 0; dy < SW_H; dy++) {
            float fy = dy / (float) (SW_H - 1);
            int rowOff = dy * SW_W;
            for (int dx = 0; dx < SW_W; dx++) {
                float fx = dx / (float) (SW_W - 1);
                int sx, sy;
                if (sensorOrientation == 270) {
                    sx = Math.round((1f - fy) * (srcW - 1));
                    sy = Math.round((1f - fx) * (srcH - 1));
                } else if (sensorOrientation == 90) {
                    sx = Math.round(fy * (srcW - 1));
                    sy = Math.round(fx * (srcH - 1));
                } else if (sensorOrientation == 180) {
                    sx = Math.round(fx * (srcW - 1));
                    sy = Math.round((1f - fy) * (srcH - 1));
                } else {
                    sx = Math.round((1f - fx) * (srcW - 1));
                    sy = Math.round(fy * (srcH - 1));
                }
                int idx = sy * rowStride + sx * pixelStride;
                int luma = (idx >= 0 && idx < bufCap) ? (yBuf.get(idx) & 0xFF) : 128;
                swPixels[rowOff + dx] = 0xFF000000 | (luma << 16) | (luma << 8) | luma;
            }
        }
        swBitmap.setPixels(swPixels, 0, SW_W, 0, 0, SW_W, SW_H);

        int found = swDetector.findFaces(swBitmap, swFaces);
        if (found > 0 && swFaces[0] != null && swFaces[0].confidence() >= 0.30f) {
            swFaces[0].getMidPoint(swMid);
            float normX = clamp(swMid.x / (float) SW_W, 0.02f, 0.98f);
            float normY = clamp(swMid.y / (float) SW_H, 0.02f, 0.98f);
            applyDetectedFace(normX, normY, "SW", now);
        } else if (now - lastAnyFaceMs > 1200L) {
            relaxToCenter(now);
        }
    }

    private final CameraCaptureSession.CaptureCallback captureCallback = new CameraCaptureSession.CaptureCallback() {
        @Override
        public void onCaptureCompleted(CameraCaptureSession session, CaptureRequest request, TotalCaptureResult result) {
            if (!running || sensorArray == null) return;
            Face[] faces = result.get(CaptureResult.STATISTICS_FACES);
            long now = System.currentTimeMillis();
            if (faces != null && faces.length > 0) {
                Face best = faces[0];
                int bestArea = 0;
                for (Face f : faces) {
                    Rect b = f.getBounds();
                    if (b == null) continue;
                    int area = b.width() * b.height();
                    if (area > bestArea) { bestArea = area; best = f; }
                }
                Rect b = best.getBounds();
                if (b != null) {
                    float sw = Math.max(sensorArray.width(), 1);
                    float sh = Math.max(sensorArray.height(), 1);
                    /* Normalized sensor coords in [-1, 1] */
                    float nx = ((b.exactCenterX() - sensorArray.left) / sw) * 2f - 1f;
                    float ny = ((b.exactCenterY() - sensorArray.top)  / sh) * 2f - 1f;

                    /* Rotate into upright selfie-mirror screen coords in [-1, 1] */
                    float sx, sy;
                    if (sensorOrientation == 270) {
                        sx = -ny;
                        sy = -nx;
                    } else if (sensorOrientation == 90) {
                        sx = ny;
                        sy = nx;
                    } else if (sensorOrientation == 180) {
                        sx = -nx;
                        sy = -ny;
                    } else {
                        sx = -nx;
                        sy = ny;
                    }
                    float normX = clamp(sx * 0.5f + 0.5f, 0.02f, 0.98f);
                    float normY = clamp(sy * 0.5f + 0.5f, 0.02f, 0.98f);
                    lastHwFaceMs = now;
                    applyDetectedFace(normX, normY, "HW", now);
                }
            }
        }
    };

    private synchronized void applyDetectedFace(float normX, float normY, String tag, long now) {
        if (!running) return;
        float sx = normX * 2f - 1f;
        float sy = normY * 2f - 1f;
        /* Positive yaw -> look screen right; positive pitch -> look screen up */
        float targetYaw   = clamp(sx * 0.90f, -0.72f, 0.72f);
        float targetPitch = clamp(-sy * 0.65f, -0.46f, 0.46f);
        float alpha = "SW".equals(tag) ? 0.36f : 0.28f;
        smoothYaw   += (targetYaw   - smoothYaw)   * alpha;
        smoothPitch += (targetPitch - smoothPitch) * alpha;
        smoothNormX += (normX       - smoothNormX) * alpha;
        smoothNormY += (normY       - smoothNormY) * alpha;
        lastAnyFaceMs = now;

        if (listener != null) listener.onGaze(smoothYaw, smoothPitch);
        emitStatus(tag, true);
    }

    private synchronized void relaxToCenter(long now) {
        if (!running) return;
        smoothYaw   *= 0.88f;
        smoothPitch *= 0.88f;
        smoothNormX += (0.5f - smoothNormX) * 0.14f;
        smoothNormY += (0.5f - smoothNormY) * 0.14f;
        if (listener != null && (Math.abs(smoothYaw) > 0.005f || Math.abs(smoothPitch) > 0.005f)) {
            listener.onGaze(smoothYaw, smoothPitch);
        }
        if (now - lastStatusEmitMs > 250L) {
            emitStatus("SEARCH", false);
        }
    }

    private void emitStatus(String tag, boolean found) {
        StatusListener sl = this.statusListener;
        if (sl == null) return;
        lastStatusEmitMs = System.currentTimeMillis();
        sl.onStatus(tag, found, smoothNormX, smoothNormY, smoothYaw, smoothPitch);
    }

    public synchronized void stop() {
        running = false;
        try { if (captureSession != null) captureSession.close(); } catch (Exception ignored) {}
        captureSession = null;
        try { if (cameraDevice != null) cameraDevice.close(); } catch (Exception ignored) {}
        cameraDevice = null;
        try { if (imageReader != null) imageReader.close(); } catch (Exception ignored) {}
        imageReader = null;
        if (bgThread != null) {
            bgThread.quitSafely();
            bgThread = null;
            bgHandler = null;
        }
        if (swBitmap != null && !swBitmap.isRecycled()) {
            swBitmap.recycle();
        }
        swBitmap = null;
        swPixels = null;
        swDetector = null;
        smoothYaw = 0f;
        smoothPitch = 0f;
        smoothNormX = 0.5f;
        smoothNormY = 0.5f;
    }

    private static float clamp(float v, float lo, float hi) {
        return Math.max(lo, Math.min(hi, v));
    }
}
