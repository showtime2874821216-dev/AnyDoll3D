package com.anydoll.desk3d.engine;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.ImageFormat;
import android.graphics.Rect;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.CaptureResult;
import android.hardware.camera2.TotalCaptureResult;
import android.hardware.camera2.params.Face;
import android.media.Image;
import android.media.ImageReader;
import android.os.Handler;
import android.os.HandlerThread;

import java.util.Collections;

/**
 * Lightweight, zero-dependency Front-Camera Real-Time Face/Eye Gaze Tracker using Android Camera2
 * hardware ISP face detection (STATISTICS_FACE_DETECT_MODE_SIMPLE / FULL).
 * Maps the user's face center relative to the front camera frame directly to smooth (yaw, pitch)
 * gaze angles so BOTH the character's eyes AND head/neck turn naturally to follow the user!
 */
public final class FrontCameraEyeTracker {
    public interface GazeListener {
        void onGaze(float yawRad, float pitchRad);
    }

    private final Context ctx;
    private final GazeListener listener;
    private HandlerThread bgThread;
    private Handler bgHandler;
    private CameraDevice cameraDevice;
    private CameraCaptureSession captureSession;
    private ImageReader imageReader;
    private Rect sensorArray;
    private int sensorOrientation = 270;
    private int faceDetectMode = CaptureRequest.STATISTICS_FACE_DETECT_MODE_SIMPLE;
    private boolean running = false;

    private float smoothYaw = 0f;
    private float smoothPitch = 0f;
    private long lastFaceMs = 0L;

    public FrontCameraEyeTracker(Context ctx, GazeListener listener) {
        this.ctx = ctx.getApplicationContext();
        this.listener = listener;
    }

    public boolean isRunning() {
        return running;
    }

    @SuppressLint("MissingPermission")
    public boolean start() {
        if (running) return true;
        CameraManager mgr = (CameraManager) ctx.getSystemService(Context.CAMERA_SERVICE);
        if (mgr == null) return false;
        try {
            String frontId = null;
            for (String id : mgr.getCameraIdList()) {
                CameraCharacteristics ch = mgr.getCameraCharacteristics(id);
                Integer facing = ch.get(CameraCharacteristics.LENS_FACING);
                if (facing != null && facing == CameraCharacteristics.LENS_FACING_FRONT) {
                    frontId = id;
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
                    break;
                }
            }
            if (frontId == null || sensorArray == null || faceDetectMode == CaptureRequest.STATISTICS_FACE_DETECT_MODE_OFF) {
                return false;
            }

            bgThread = new HandlerThread("AnyDollEyeTrack");
            bgThread.start();
            bgHandler = new Handler(bgThread.getLooper());

            /* Minimal dummy ImageReader sink so Camera2 runs ISP face detection without showing a preview */
            imageReader = ImageReader.newInstance(160, 120, ImageFormat.YUV_420_888, 2);
            imageReader.setOnImageAvailableListener(reader -> {
                Image img = reader.acquireLatestImage();
                if (img != null) img.close();
            }, bgHandler);

            running = true;
            mgr.openCamera(frontId, new CameraDevice.StateCallback() {
                @Override
                public void onOpened(CameraDevice camera) {
                    if (!running) { camera.close(); return; }
                    cameraDevice = camera;
                    startSession();
                }

                @Override
                public void onDisconnected(CameraDevice camera) {
                    stop();
                }

                @Override
                public void onError(CameraDevice camera, int error) {
                    stop();
                }
            }, bgHandler);
            return true;
        } catch (Exception ex) {
            stop();
            return false;
        }
    }

    private void startSession() {
        if (cameraDevice == null || imageReader == null || !running) return;
        try {
            CaptureRequest.Builder req = cameraDevice.createCaptureRequest(CameraDevice.TEMPLATE_PREVIEW);
            req.addTarget(imageReader.getSurface());
            req.set(CaptureRequest.STATISTICS_FACE_DETECT_MODE, faceDetectMode);
            req.set(CaptureRequest.CONTROL_MODE, CaptureRequest.CONTROL_MODE_AUTO);
            req.set(CaptureRequest.CONTROL_AF_MODE, CaptureRequest.CONTROL_AF_MODE_CONTINUOUS_VIDEO);

            cameraDevice.createCaptureSession(
                    Collections.singletonList(imageReader.getSurface()),
                    new CameraCaptureSession.StateCallback() {
                        @Override
                        public void onConfigured(CameraCaptureSession session) {
                            if (!running || cameraDevice == null) { session.close(); return; }
                            captureSession = session;
                            try {
                                session.setRepeatingRequest(req.build(), captureCallback, bgHandler);
                            } catch (Exception ignored) {
                                stop();
                            }
                        }

                        @Override
                        public void onConfigureFailed(CameraCaptureSession session) {
                            stop();
                        }
                    }, bgHandler);
        } catch (Exception ignored) {
            stop();
        }
    }

    private final CameraCaptureSession.CaptureCallback captureCallback = new CameraCaptureSession.CaptureCallback() {
        @Override
        public void onCaptureCompleted(CameraCaptureSession session, CaptureRequest request, TotalCaptureResult result) {
            if (!running || listener == null || sensorArray == null) return;
            Face[] faces = result.get(CaptureResult.STATISTICS_FACES);
            long now = System.currentTimeMillis();
            if (faces != null && faces.length > 0) {
                /* Pick the largest (closest) face */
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

                    /* Rotate sensor coordinates into portrait selfie-mirror view */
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
                        sx = nx;
                        sy = ny;
                    }

                    /* Map face offset to comfortable character head+eye gaze angles */
                    float targetYaw   = clamp(sx * 0.85f, -0.72f, 0.72f);
                    float targetPitch = clamp(-sy * 0.65f, -0.46f, 0.46f);
                    smoothYaw   += (targetYaw   - smoothYaw)   * 0.28f;
                    smoothPitch += (targetPitch - smoothPitch) * 0.28f;
                    lastFaceMs = now;
                    listener.onGaze(smoothYaw, smoothPitch);
                }
            } else if (now - lastFaceMs > 1200L) {
                /* Gently relax back to center when no face is seen */
                smoothYaw   *= 0.90f;
                smoothPitch *= 0.90f;
                if (Math.abs(smoothYaw) > 0.005f || Math.abs(smoothPitch) > 0.005f) {
                    listener.onGaze(smoothYaw, smoothPitch);
                }
            }
        }
    };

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
        smoothYaw = 0f;
        smoothPitch = 0f;
    }

    private static float clamp(float v, float lo, float hi) {
        return Math.max(lo, Math.min(hi, v));
    }
}
