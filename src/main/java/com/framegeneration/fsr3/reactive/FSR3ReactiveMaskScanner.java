package com.framegeneration.fsr3.reactive;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ConcurrentHashMap;
import org.joml.Matrix4f;
import org.joml.Vector3f;
import org.slf4j.Logger;
import com.mojang.logging.LogUtils;
import com.framegeneration.fsr3.FSR3Logger;

/**
 * @brief FSR3ReactiveMaskScanner component for framegeneration
 * @details Provides functionality for the FSR3ReactiveMaskScanner module.
 */
public class FSR3ReactiveMaskScanner {
    private static final Logger LOGGER = LogUtils.getLogger();

    private static volatile FSR3ReactiveMaskScanner instance;
    private static final Object LOCK = new Object();

    private final List<ReactiveObject> reactiveObjects = new ArrayList<>();
    private final ConcurrentHashMap<String, Integer> objectTypeCounts = new ConcurrentHashMap<>();

    private boolean enabled = true;
    private float transparencyThreshold = 0.5f;
    private float particleThreshold = 0.6f;

    private int particleCount = 0;
    private int transparentBlockCount = 0;
    private int uiElementCount = 0;

    private int frameWidth = 0;
    private int frameHeight = 0;

    private Matrix4f viewProjectionMatrix = new Matrix4f();
    private Matrix4f inverseViewProjectionMatrix = new Matrix4f();

    private boolean inParticleFrame = false;
    private boolean inTransparentFrame = false;

    public static class ReactiveObject {
        public float x, y, z;
        public float screenX, screenY;
        public float width, height;
        public String type;
        public float alpha;
        public int age;
        public ObjectType objectType;
        public float maskValue;

        public ReactiveObject(float x, float y, float z, String type, float alpha, int age, ObjectType objectType) {
            this.x = x;
            this.y = y;
            this.z = z;
            this.type = type;
            this.alpha = alpha;
            this.age = age;
            this.objectType = objectType;
            this.maskValue = calculateMaskValue(alpha, objectType);
        }

        public ReactiveObject(float screenX, float screenY, float width, float height, String type, float alpha, ObjectType objectType) {
            this.screenX = screenX;
            this.screenY = screenY;
            this.width = width;
            this.height = height;
            this.type = type;
            this.alpha = alpha;
            this.objectType = objectType;
            this.maskValue = calculateMaskValue(alpha, objectType);
        }

        private static float calculateMaskValue(float alpha, ObjectType objectType) {
            switch (objectType) {
                case PARTICLE:
                    return 1.0f;
                case TRANSPARENT_BLOCK:
                    return Math.max(0.5f, 1.0f - alpha);
                case UI_ELEMENT:
                    return 1.0f;
                case ENTITY:
                    return alpha < 0.9f ? 0.8f : 0.0f;
                default:
                    return alpha < 0.95f ? 0.5f : 0.0f;
            }
        }
    }

    public enum ObjectType {
        PARTICLE,
        TRANSPARENT_BLOCK,
        ENTITY,
        UI_ELEMENT,
        OTHER
    }

    protected FSR3ReactiveMaskScanner() {
    }

    public static FSR3ReactiveMaskScanner getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3ReactiveMaskScanner();
                }
            }
        }
        return instance;
    }

    public void initialize(int width, int height) {
        this.frameWidth = width;
        this.frameHeight = height;
        FSR3Logger.info("Reactive mask scanner initialized: {}x{}", width, height);
    }

    public void setViewProjectionMatrix(Matrix4f viewProj) {
        if (viewProj == null) {
            LOGGER.warn("setViewProjectionMatrix called with null");
            return;
        }
        this.viewProjectionMatrix.set(viewProj);
        this.inverseViewProjectionMatrix.set(viewProj).invert();
    }

    public void registerParticle(double x, double y, double z, String type, float alpha, int age) {
        if (!enabled) return;

        if (alpha < transparencyThreshold) {
            ReactiveObject obj = new ReactiveObject(
                (float) x, (float) y, (float) z, type, alpha, age, ObjectType.PARTICLE
            );

            projectToScreen(obj);

            synchronized (reactiveObjects) {
                reactiveObjects.add(obj);
            }

            objectTypeCounts.merge("particle", 1, Integer::sum);
        }
    }

    public void registerTransparentBlock(int x, int y, int z, String blockType, float alpha) {
        if (!enabled) return;

        ReactiveObject obj = new ReactiveObject(
            x, y, z, blockType, alpha, 0, ObjectType.TRANSPARENT_BLOCK
        );

        projectToScreen(obj);

        synchronized (reactiveObjects) {
            reactiveObjects.add(obj);
        }

        transparentBlockCount++;
        objectTypeCounts.merge("transparent_block", 1, Integer::sum);
    }

    public void registerEntity(int entityId, String entityType, float alpha, double x, double y, double z) {
        if (!enabled) return;

        ReactiveObject obj = new ReactiveObject(
            (float) x, (float) y, (float) z, entityType, alpha, 0, ObjectType.ENTITY
        );

        projectToScreen(obj);

        synchronized (reactiveObjects) {
            reactiveObjects.add(obj);
        }

        objectTypeCounts.merge("entity", 1, Integer::sum);
    }

    public void registerUIElement(String elementId, int screenX, int screenY, int width, int height) {
        if (!enabled) return;

        ReactiveObject obj = new ReactiveObject(
            screenX, screenY, width, height, elementId, 1.0f, ObjectType.UI_ELEMENT
        );

        synchronized (reactiveObjects) {
            reactiveObjects.add(obj);
        }

        uiElementCount++;
        objectTypeCounts.merge("ui_element", 1, Integer::sum);
    }

    private void projectToScreen(ReactiveObject obj) {
        if (obj == null) {
            return;
        }

        if (frameWidth <= 0 || frameHeight <= 0) {
            obj.screenX = 0;
            obj.screenY = 0;
            return;
        }

        Vector3f worldPos = new Vector3f(obj.x, obj.y, obj.z);
        Vector3f clipPos = new Vector3f();
        viewProjectionMatrix.transformPosition(worldPos, clipPos);

        float ndcX = clipPos.x / clipPos.z;
        float ndcY = clipPos.y / clipPos.z;

        obj.screenX = (ndcX + 1.0f) * 0.5f * frameWidth;
        obj.screenY = (1.0f - ndcY) * 0.5f * frameHeight;
    }

    public void beginParticleFrame() {
        inParticleFrame = true;
    }

    public void endParticleFrame() {
        inParticleFrame = false;
    }

    public void beginTransparentFrame() {
        inTransparentFrame = true;
    }

    public void endTransparentFrame() {
        inTransparentFrame = false;
    }

    public List<ReactiveObject> getReactiveObjects() {
        synchronized (reactiveObjects) {
            return new ArrayList<>(reactiveObjects);
        }
    }

    public void clearFrame() {
        synchronized (reactiveObjects) {
            reactiveObjects.clear();
        }
        objectTypeCounts.clear();
        particleCount = 0;
        transparentBlockCount = 0;
        uiElementCount = 0;
    }

    public int getReactiveObjectCount() {
        synchronized (reactiveObjects) {
            return reactiveObjects.size();
        }
    }

    public void setEnabled(boolean enabled) {
        this.enabled = enabled;
        LOGGER.debug("Reactive mask scanner {}", enabled ? "enabled" : "disabled");
    }

    public boolean isEnabled() {
        return enabled;
    }

    public void setTransparencyThreshold(float threshold) {
        this.transparencyThreshold = Math.max(0.0f, Math.min(1.0f, threshold));
    }

    public float getTransparencyThreshold() {
        return transparencyThreshold;
    }

    public void setParticleThreshold(float threshold) {
        this.particleThreshold = Math.max(0.0f, Math.min(1.0f, threshold));
    }

    public float getParticleThreshold() {
        return particleThreshold;
    }

    public void setParticleCount(int count) {
        this.particleCount = count;
    }

    public int getParticleCount() {
        return particleCount;
    }

    public int getTransparentBlockCount() {
        return transparentBlockCount;
    }

    public int getUIElementCount() {
        return uiElementCount;
    }

    public boolean isInParticleFrame() {
        return inParticleFrame;
    }

    public boolean isInTransparentFrame() {
        return inTransparentFrame;
    }

    public byte[] generateReactiveMaskData(int width, int height) {
        byte[] maskData = new byte[width * height];

        List<ReactiveObject> objects;
        synchronized (reactiveObjects) {
            objects = new ArrayList<>(reactiveObjects);
        }

        for (ReactiveObject obj : objects) {
            if (obj.objectType == ObjectType.UI_ELEMENT) {
                int screenX = (int) obj.screenX;
                int screenY = (int) obj.screenY;
                int w = (int) obj.width;
                int h = (int) obj.height;

                for (int dy = 0; dy < h; dy++) {
                    for (int dx = 0; dx < w; dx++) {
                        int px = screenX + dx;
                        int py = screenY + dy;

                        if (px >= 0 && px < width && py >= 0 && py < height) {
                            int idx = py * width + px;
                            maskData[idx] = (byte) (obj.maskValue * 255);
                        }
                    }
                }
            } else {
                int screenX = (int) obj.screenX;
                int screenY = (int) obj.screenY;

                int radius = getRadiusForObjectType(obj.objectType);

                for (int dy = -radius; dy <= radius; dy++) {
                    for (int dx = -radius; dx <= radius; dx++) {
                        int px = screenX + dx;
                        int py = screenY + dy;

                        if (px >= 0 && px < width && py >= 0 && py < height) {
                            float dist = (float) Math.sqrt(dx * dx + dy * dy);
                            if (dist <= radius) {
                                int idx = py * width + px;
                                float falloff = 1.0f - (dist / radius);
                                byte value = (byte) (obj.maskValue * falloff * 255);
                                maskData[idx] = (byte) Math.max(maskData[idx] & 0xFF, value & 0xFF);
                            }
                        }
                    }
                }
            }
        }

        return maskData;
    }

    private int getRadiusForObjectType(ObjectType type) {
        switch (type) {
            case PARTICLE:
                return 5;
            case TRANSPARENT_BLOCK:
                return 16;
            case ENTITY:
                return 10;
            default:
                return 3;
        }
    }

    public void detectTransparencyFromAlpha(int colorTextureId, float alphaThreshold) {
        if (!enabled) return;

        FSR3ReactiveMaskManager maskManager = FSR3ReactiveMaskManager.getInstance();
        if (maskManager != null && maskManager.isInitialized()) {
            maskManager.markWithAlphaDetection(colorTextureId, alphaThreshold);
        }
    }

    public void printStatistics() {
        FSR3Logger.info("Reactive mask scanner statistics:");
        FSR3Logger.info("  Total objects: {}", getReactiveObjectCount());
        FSR3Logger.info("  Particles: {}", particleCount);
        FSR3Logger.info("  Transparent blocks: {}", transparentBlockCount);
        FSR3Logger.info("  UI elements: {}", uiElementCount);
        FSR3Logger.info("  Transparency threshold: {}", transparencyThreshold);
        FSR3Logger.info("  Particle threshold: {}", particleThreshold);
    }

    public void cleanup() {
        clearFrame();
        enabled = true;
        inParticleFrame = false;
        inTransparentFrame = false;
    }
}
