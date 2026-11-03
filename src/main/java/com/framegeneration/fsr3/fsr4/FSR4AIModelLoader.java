package com.framegeneration.fsr3.fsr4;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.security.MessageDigest;
import org.slf4j.LoggerFactory;
import org.slf4j.Logger;
import com.framegeneration.config.FSR3Constants;

/**
 * FSR4 AI Model Loader — loads ONNX/custom-format FSR4 AI upscaling models.
 *
 * <p>P0-03 Fix: Resource path corrected to use "/models/fsr4/" which matches the actual
 * resource location (previously pointed to non-existent "/fsr4_models/").
 */
public class FSR4AIModelLoader {
    private static final Logger LOGGER = LoggerFactory.getLogger(FSR3Constants.MOD_ID + "/FSR4AIModelLoader");

    private static final byte[] MODEL_MAGIC = new byte[]{0x46, 0x53, 0x52, 0x34};
    private static final int MODEL_VERSION = 1;

    private static FSR4AIModelLoader instance;

    public static synchronized FSR4AIModelLoader getInstance() {
        if (instance == null) {
            instance = new FSR4AIModelLoader();
        }
        return instance;
    }

    private boolean modelLoaded = false;
    private String modelPath = null;
    private long modelSize = 0;
    private byte[] modelData = null;
    private String modelHash = null;

    protected FSR4AIModelLoader() {
    }

    /**
     * Load an FSR4 model from an absolute file path.
     *
     * @param filePath absolute path to the model file
     * @return true if model was loaded and validated successfully
     */
    public boolean loadModel(String filePath) {
        if (filePath == null || filePath.isEmpty()) {
            LOGGER.error("File path is null or empty");
            return false;
        }

        LOGGER.info("Loading FSR4 AI model from: {}", filePath);

        try {
            Path path = Paths.get(filePath);

            if (!Files.exists(path)) {
                LOGGER.error("File not found: {}", filePath);
                return false;
            }

            long fileSize = Files.size(path);
            LOGGER.info("File size: {} bytes", fileSize);

            if (fileSize < 48) {
                LOGGER.error("File too small (minimum 48 bytes required for header + checksum)");
                return false;
            }

            byte[] fileData = Files.readAllBytes(path);

            if (!validateModelHeader(fileData)) {
                LOGGER.error("Invalid model header");
                return false;
            }

            if (!validateModelChecksum(fileData)) {
                LOGGER.error("Checksum validation failed");
                return false;
            }

            modelData = fileData;
            modelPath = filePath;
            modelSize = fileSize;
            modelLoaded = true;

            modelHash = bytesToHex(computeSHA256(fileData));

            LOGGER.info("[OK] FSR4 AI model loaded");
            LOGGER.info("  Path: {}", filePath);
            LOGGER.info("  Size: {} bytes", modelSize);
            LOGGER.info("  SHA-256: {}", modelHash);
            LOGGER.info("  Version: {}", MODEL_VERSION);

            return true;

        } catch (IOException e) {
            LOGGER.error("IOException while loading model: {}", e.getMessage(), e);
            return false;
        }
    }

    /**
     * Load an FSR4 model from classpath resources.
     *
     * <p>P0-03 Fix: Resource path updated from "/fsr4_models/" to "/models/fsr4/" to match
     * the actual location of model files in src/main/resources/models/.
     *
     * @param resourceName name of the resource file (without prefix path)
     * @return true if model was loaded and validated successfully
     */
    public boolean loadModelFromResources(String resourceName) {
        LOGGER.info("Loading FSR4 AI model from resources: {}", resourceName);

        // P0-03 Fix: Using correct resource path that matches the actual file location
        String resourcePath = "/models/fsr4/" + resourceName;
        try (InputStream inputStream = getClass().getResourceAsStream(resourcePath)) {

            if (inputStream == null) {
                LOGGER.error("Resource not found: {}", resourcePath);
                return false;
            }

            byte[] fileData = readAllBytes(inputStream);

            if (!validateModelHeader(fileData)) {
                LOGGER.error("Invalid model header (from resources)");
                return false;
            }

            if (!validateModelChecksum(fileData)) {
                LOGGER.error("Checksum validation failed (from resources)");
                return false;
            }

            modelData = fileData;
            modelPath = "resources:" + resourcePath;
            modelSize = fileData.length;
            modelLoaded = true;

            modelHash = bytesToHex(computeSHA256(fileData));

            LOGGER.info("[OK] FSR4 AI model loaded from resources");
            LOGGER.info("  Resource: {}", resourcePath);
            LOGGER.info("  Size: {} bytes", modelSize);
            LOGGER.info("  SHA-256: {}", modelHash);

            return true;

        } catch (IOException e) {
            LOGGER.error("IOException while loading model from resources: {}", e.getMessage(), e);
            return false;
        }
    }

    /**
     * Validate the model file header (magic bytes + version).
     *
     * @param data raw model file bytes
     * @return true if header is valid
     */
    boolean validateModelHeader(byte[] data) {
        if (data.length < 16) {
            return false;
        }

        for (int i = 0; i < 4; i++) {
            if (data[i] != MODEL_MAGIC[i]) {
                LOGGER.error("Invalid magic bytes: expected FSR4, got {}",
                    String.format("%02X %02X %02X %02X", data[0], data[1], data[2], data[3]));
                return false;
            }
        }

        ByteBuffer buffer = ByteBuffer.wrap(data, 4, 4).order(ByteOrder.LITTLE_ENDIAN);
        int version = buffer.getInt();

        if (version != MODEL_VERSION) {
            LOGGER.error("Unsupported model version: expected {}, got {}", MODEL_VERSION, version);
            return false;
        }

        LOGGER.debug("Model header validation passed");
        return true;
    }

    /**
     * Validate model checksum (SHA-256 of data bytes must match trailing 32 bytes).
     *
     * @param data raw model file bytes (data + 32-byte SHA-256 trailer)
     * @return true if checksum matches
     */
    private boolean validateModelChecksum(byte[] data) {
        if (data.length < 48) {
            return false;
        }

        int dataLength = data.length - 32;
        byte[] expectedHash = new byte[32];
        System.arraycopy(data, dataLength, expectedHash, 0, 32);

        byte[] actualHash = computeSHA256(java.util.Arrays.copyOfRange(data, 0, dataLength));

        if (actualHash == null) {
            return false;
        }

        if (!java.util.Arrays.equals(expectedHash, actualHash)) {
            LOGGER.error("Model checksum mismatch: expected hash does not match computed hash");
            return false;
        }

        LOGGER.debug("Model checksum validation passed");
        return true;
    }

    private byte[] computeSHA256(byte[] data) {
        try {
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            byte[] hash = digest.digest(data);
            return hash;
        } catch (Exception e) {
            LOGGER.error("Failed to compute SHA-256: {}", e.getMessage());
            return null;
        }
    }

    private String computeSHA256Hex(byte[] data, int offset, int length) {
        try {
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            digest.update(data, offset, length);
            byte[] hash = digest.digest();

            StringBuilder sb = new StringBuilder();
            for (byte b : hash) {
                sb.append(String.format("%02x", b));
            }

            return sb.toString();
        } catch (Exception e) {
            LOGGER.error("Failed to compute SHA-256 hex: {}", e.getMessage());
            return null;
        }
    }

    private String bytesToHex(byte[] bytes) {
        if (bytes == null) {
            return "unknown";
        }
        StringBuilder sb = new StringBuilder();
        for (byte b : bytes) {
            sb.append(String.format("%02x", b));
        }
        return sb.toString();
    }

    private byte[] readAllBytes(InputStream inputStream) throws IOException {
        ByteArrayOutputStream buffer = new ByteArrayOutputStream();
        byte[] data = new byte[4096];
        int nRead;

        while ((nRead = inputStream.read(data, 0, data.length)) != -1) {
            buffer.write(data, 0, nRead);
        }

        return buffer.toByteArray();
    }

    public byte[] getModelData() {
        return modelData;
    }

    public String getModelPath() {
        return modelPath;
    }

    public long getModelSize() {
        return modelSize;
    }

    public String getModelHash() {
        return modelHash;
    }

    public boolean isModelLoaded() {
        return modelLoaded;
    }

    public void unloadModel() {
        modelData = null;
        modelPath = null;
        modelSize = 0;
        modelHash = null;
        modelLoaded = false;

        LOGGER.info("FSR4 AI model unloaded");
    }

    public String getModelInfo() {
        StringBuilder sb = new StringBuilder();
        sb.append("FSR4 AI Model Info\n");
        sb.append("==================\n");
        sb.append("Loaded: ").append(modelLoaded ? "yes" : "no").append("\n");

        if (modelLoaded) {
            sb.append("Path: ").append(modelPath).append("\n");
            sb.append("Size: ").append(modelSize).append(" bytes\n");
            sb.append("SHA-256: ").append(modelHash).append("\n");
            sb.append("Version: ").append(MODEL_VERSION).append("\n");
        }

        return sb.toString();
    }

    public void printModelInfo() {
        LOGGER.info(getModelInfo());
    }
}
