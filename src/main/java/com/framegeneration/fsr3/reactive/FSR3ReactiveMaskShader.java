package com.framegeneration.fsr3.reactive;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import org.lwjgl.opengl.GL32C;
import org.lwjgl.system.MemoryStack;
import com.framegeneration.fsr3.FSR3Logger;

/**
 * @brief FSR3ReactiveMaskShader component for framegeneration
 * @details Provides functionality for the FSR3ReactiveMaskShader module.
 */
public class FSR3ReactiveMaskShader {

    private static volatile FSR3ReactiveMaskShader instance;
    private static final Object LOCK = new Object();

    private int shaderProgram = 0;
    private int vertexShader = 0;
    private int fragmentShader = 0;

    private int uReactiveValueLocation = -1;
    private int uIsTransparentLocation = -1;
    private int uIsParticleLocation = -1;
    private int uIsUILocation = -1;
    private int uScreenSizeLocation = -1;
    private int uColorTextureLocation = -1;
    private int uAlphaThresholdLocation = -1;
    private int uUseAlphaDetectionLocation = -1;

    private int vao = 0;
    private int vbo = 0;
    private int ebo = 0;

    private volatile boolean initialized = false;

    public static FSR3ReactiveMaskShader getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3ReactiveMaskShader();
                }
            }
        }
        return instance;
    }

    protected FSR3ReactiveMaskShader() {
    }

    public void initialize() {
        if (initialized) {
            FSR3Logger.warn("Reactive mask shader already initialized");
            return;
        }

        FSR3Logger.info("Initializing Reactive Mask Shader...");

        try {
            String vertexSource = getVertexShaderSource();
            vertexShader = compileShader(GL32C.GL_VERTEX_SHADER, vertexSource);

            String fragmentSource = getFragmentShaderSource();
            fragmentShader = compileShader(GL32C.GL_FRAGMENT_SHADER, fragmentSource);

            shaderProgram = GL32C.glCreateProgram();
            GL32C.glAttachShader(shaderProgram, vertexShader);
            GL32C.glAttachShader(shaderProgram, fragmentShader);
            GL32C.glLinkProgram(shaderProgram);

            try (MemoryStack stack = MemoryStack.stackPush()) {
                IntBuffer status = stack.mallocInt(1);
                GL32C.glGetProgramiv(shaderProgram, GL32C.GL_LINK_STATUS, status);
                if (status.get(0) != GL32C.GL_TRUE) {
                    String log = GL32C.glGetProgramInfoLog(shaderProgram, 1024);
                    FSR3Logger.error("Shader program link failed: {}", log);
                    throw new RuntimeException("Shader program link failed");
                }
            }

            uReactiveValueLocation = GL32C.glGetUniformLocation(shaderProgram, "uReactiveValue");
            uIsTransparentLocation = GL32C.glGetUniformLocation(shaderProgram, "uIsTransparent");
            uIsParticleLocation = GL32C.glGetUniformLocation(shaderProgram, "uIsParticle");
            uIsUILocation = GL32C.glGetUniformLocation(shaderProgram, "uIsUI");
            uScreenSizeLocation = GL32C.glGetUniformLocation(shaderProgram, "uScreenSize");
            uColorTextureLocation = GL32C.glGetUniformLocation(shaderProgram, "uColorTexture");
            uAlphaThresholdLocation = GL32C.glGetUniformLocation(shaderProgram, "uAlphaThreshold");
            uUseAlphaDetectionLocation = GL32C.glGetUniformLocation(shaderProgram, "uUseAlphaDetection");

            createFullscreenQuad();

            initialized = true;
            FSR3Logger.info("Reactive Mask Shader initialized successfully");

        } catch (Exception e) {
            FSR3Logger.error("Reactive Mask Shader initialization failed", e);
            throw new RuntimeException("Reactive Mask Shader initialization failed", e);
        }
    }

    private String getVertexShaderSource() {
        return "#version 330 core\n" +
               "\n" +
               "layout(location = 0) in vec2 aPosition;\n" +
               "layout(location = 1) in vec2 aTexCoord;\n" +
               "\n" +
               "out vec2 vTexCoord;\n" +
               "\n" +
               "void main() {\n" +
               "    gl_Position = vec4(aPosition, 0.0, 1.0);\n" +
               "    vTexCoord = aTexCoord;\n" +
               "}\n";
    }

    private String getFragmentShaderSource() {
        return "#version 330 core\n" +
               "\n" +
               "in vec2 vTexCoord;\n" +
               "\n" +
               "out vec4 FragColor;\n" +
               "\n" +
               "uniform float uReactiveValue;\n" +
               "uniform int uIsTransparent;\n" +
               "uniform int uIsParticle;\n" +
               "uniform int uIsUI;\n" +
               "uniform vec2 uScreenSize;\n" +
               "uniform sampler2D uColorTexture;\n" +
               "uniform float uAlphaThreshold;\n" +
               "uniform int uUseAlphaDetection;\n" +
               "\n" +
               "void main() {\n" +
               "    float maskValue = 0.0;\n" +
               "    \n" +
               "    if (uUseAlphaDetection == 1) {\n" +
               "        vec4 color = texture(uColorTexture, vTexCoord);\n" +
               "        float alpha = color.a;\n" +
               "        \n" +
               "        if (alpha > 0.01 && alpha < uAlphaThreshold) {\n" +
               "            maskValue = 1.0 - (alpha / uAlphaThreshold);\n" +
               "            maskValue = max(maskValue, 0.5);\n" +
               "        }\n" +
               "        \n" +
               "        float luminance = dot(color.rgb, vec3(0.299, 0.587, 0.114));\n" +
               "        if (alpha > 0.1 && alpha < 0.9 && luminance > 0.5) {\n" +
               "            maskValue = max(maskValue, 0.8);\n" +
               "        }\n" +
               "    } else {\n" +
               "        if (uIsTransparent == 1) {\n" +
               "            maskValue = uReactiveValue;\n" +
               "        } else if (uIsParticle == 1) {\n" +
               "            maskValue = uReactiveValue;\n" +
               "        } else if (uIsUI == 1) {\n" +
               "            maskValue = uReactiveValue;\n" +
               "        } else {\n" +
               "            maskValue = uReactiveValue;\n" +
               "        }\n" +
               "    }\n" +
               "    \n" +
               "    FragColor = vec4(maskValue, 0.0, 0.0, 1.0);\n" +
               "}\n";
    }

    private int compileShader(int type, String source) {
        int shader = GL32C.glCreateShader(type);
        GL32C.glShaderSource(shader, source);
        GL32C.glCompileShader(shader);

        try (MemoryStack stack = MemoryStack.stackPush()) {
            IntBuffer status = stack.mallocInt(1);
            GL32C.glGetShaderiv(shader, GL32C.GL_COMPILE_STATUS, status);
            if (status.get(0) != GL32C.GL_TRUE) {
                String log = GL32C.glGetShaderInfoLog(shader, 1024);
                FSR3Logger.error("Shader compilation failed: {}", log);
                GL32C.glDeleteShader(shader);
                throw new RuntimeException(": " + log);
            }
        }

        return shader;
    }

    private void createFullscreenQuad() {
        float[] vertices = {
            -1.0f, -1.0f, 0.0f, 0.0f,
             1.0f, -1.0f, 1.0f, 0.0f,
             1.0f,  1.0f, 1.0f, 1.0f,
            -1.0f,  1.0f, 0.0f, 1.0f
        };

        int[] indices = { 0, 1, 2, 0, 2, 3 };

        int[] vaos = new int[1];
        GL32C.glGenVertexArrays(vaos);
        vao = vaos[0];
        GL32C.glBindVertexArray(vao);

        int[] vbos = new int[1];
        GL32C.glGenBuffers(vbos);
        vbo = vbos[0];
        GL32C.glBindBuffer(GL32C.GL_ARRAY_BUFFER, vbo);

        FloatBuffer vertexBuffer = ByteBuffer.allocateDirect(vertices.length * 4)
            .asFloatBuffer()
            .put(vertices)
            .flip();
        GL32C.glBufferData(GL32C.GL_ARRAY_BUFFER, vertexBuffer, GL32C.GL_STATIC_DRAW);

        int[] ebos = new int[1];
        GL32C.glGenBuffers(ebos);
        ebo = ebos[0];
        GL32C.glBindBuffer(GL32C.GL_ELEMENT_ARRAY_BUFFER, ebo);

        java.nio.IntBuffer indexBuffer = java.nio.ByteBuffer.allocateDirect(indices.length * 4)
            .order(java.nio.ByteOrder.nativeOrder())
            .asIntBuffer()
            .put(indices);
        indexBuffer.flip();
        GL32C.glBufferData(GL32C.GL_ELEMENT_ARRAY_BUFFER, indexBuffer, GL32C.GL_STATIC_DRAW);

        GL32C.glEnableVertexAttribArray(0);
        GL32C.glVertexAttribPointer(0, 2, GL32C.GL_FLOAT, false, 16, 0);
        GL32C.glEnableVertexAttribArray(1);
        GL32C.glVertexAttribPointer(1, 2, GL32C.GL_FLOAT, false, 16, 8);

        GL32C.glBindVertexArray(0);
    }

    public void bind() {
        if (!initialized) return;
        GL32C.glUseProgram(shaderProgram);
        GL32C.glBindVertexArray(vao);
    }

    public void unbind() {
        GL32C.glBindVertexArray(0);
        GL32C.glUseProgram(0);
    }

    public void setUniforms(float reactiveValue, boolean isTransparent, boolean isParticle, boolean isUI, int screenWidth, int screenHeight) {
        if (!initialized) return;

        GL32C.glUniform1f(uReactiveValueLocation, reactiveValue);
        GL32C.glUniform1i(uIsTransparentLocation, isTransparent ? 1 : 0);
        GL32C.glUniform1i(uIsParticleLocation, isParticle ? 1 : 0);
        GL32C.glUniform1i(uIsUILocation, isUI ? 1 : 0);
        GL32C.glUniform2f(uScreenSizeLocation, screenWidth, screenHeight);
        GL32C.glUniform1i(uUseAlphaDetectionLocation, 0);
    }

    public void setAlphaDetectionUniforms(int colorTextureId, float alphaThreshold, int screenWidth, int screenHeight) {
        if (!initialized) return;

        GL32C.glUniform1i(uUseAlphaDetectionLocation, 1);
        GL32C.glUniform1f(uAlphaThresholdLocation, alphaThreshold);
        GL32C.glUniform2f(uScreenSizeLocation, screenWidth, screenHeight);
        GL32C.glUniform1i(uColorTextureLocation, 0);

        GL32C.glActiveTexture(GL32C.GL_TEXTURE0);
        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, colorTextureId);
    }

    public void drawFullscreenQuad() {
        if (!initialized) return;

        GL32C.glDrawElements(GL32C.GL_TRIANGLES, 6, GL32C.GL_UNSIGNED_INT, 0);
    }

    public void drawMaskedRegion(float x0, float y0, float x1, float y1, int screenWidth, int screenHeight) {
        if (!initialized) return;

        float[] vertices = {
            x0, y0, 0.0f, 0.0f,
            x1, y0, 1.0f, 0.0f,
            x1, y1, 1.0f, 1.0f,
            x0, y1, 0.0f, 1.0f
        };

        FloatBuffer vertexBuffer = ByteBuffer.allocateDirect(vertices.length * 4)
            .asFloatBuffer()
            .put(vertices)
            .flip();

        GL32C.glBindBuffer(GL32C.GL_ARRAY_BUFFER, vbo);
        GL32C.glBufferSubData(GL32C.GL_ARRAY_BUFFER, 0, vertexBuffer);
        GL32C.glBindBuffer(GL32C.GL_ARRAY_BUFFER, 0);

        drawFullscreenQuad();
    }

    public void cleanup() {
        if (!initialized) return;

        if (ebo != 0) {
            int[] buffers = new int[]{ebo};
            GL32C.glDeleteBuffers(buffers);
            ebo = 0;
        }
        if (vbo != 0) {
            int[] buffers = new int[]{vbo};
            GL32C.glDeleteBuffers(buffers);
            vbo = 0;
        }
        if (vao != 0) {
            int[] arrays = new int[]{vao};
            GL32C.glDeleteVertexArrays(arrays);
            vao = 0;
        }
        if (shaderProgram != 0) {
            GL32C.glDeleteProgram(shaderProgram);
            shaderProgram = 0;
        }
        if (vertexShader != 0) {
            GL32C.glDeleteShader(vertexShader);
            vertexShader = 0;
        }
        if (fragmentShader != 0) {
            GL32C.glDeleteShader(fragmentShader);
            fragmentShader = 0;
        }

        initialized = false;
        FSR3Logger.info("Reactive Mask Shader cleaned up");
    }

    public boolean isInitialized() {
        return initialized;
    }

    public int getShaderProgram() {
        return shaderProgram;
    }
}
