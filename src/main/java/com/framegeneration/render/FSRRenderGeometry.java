package com.framegeneration.render;

import org.lwjgl.opengl.GL30;

final class FSRRenderGeometry {
    private static final float[] QUAD_VERTICES = {
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 1.0f
    };

    private static final int[] QUAD_INDICES = {0, 1, 2, 0, 2, 3};

    private int quadVAO = 0;
    private int quadVBO = 0;
    private int quadEBO = 0;
    private int defaultTexture = 0;

    void createQuadVAO() {
        quadVAO = GL30.glGenVertexArrays();
        GL30.glBindVertexArray(quadVAO);

        quadVBO = GL30.glGenBuffers();
        GL30.glBindBuffer(GL30.GL_ARRAY_BUFFER, quadVBO);
        java.nio.FloatBuffer vertexBuffer = java.nio.ByteBuffer.allocateDirect(QUAD_VERTICES.length * 4)
            .order(java.nio.ByteOrder.nativeOrder()).asFloatBuffer();
        vertexBuffer.put(QUAD_VERTICES).flip();
        GL30.glBufferData(GL30.GL_ARRAY_BUFFER, vertexBuffer, GL30.GL_STATIC_DRAW);

        quadEBO = GL30.glGenBuffers();
        GL30.glBindBuffer(GL30.GL_ELEMENT_ARRAY_BUFFER, quadEBO);
        java.nio.IntBuffer indexBuffer = java.nio.ByteBuffer.allocateDirect(QUAD_INDICES.length * 4)
            .order(java.nio.ByteOrder.nativeOrder()).asIntBuffer();
        indexBuffer.put(QUAD_INDICES).flip();
        GL30.glBufferData(GL30.GL_ELEMENT_ARRAY_BUFFER, indexBuffer, GL30.GL_STATIC_DRAW);

        GL30.glVertexAttribPointer(0, 2, GL30.GL_FLOAT, false, 4 * 4, 0);
        GL30.glEnableVertexAttribArray(0);
        GL30.glVertexAttribPointer(1, 2, GL30.GL_FLOAT, false, 4 * 4, 2 * 4);
        GL30.glEnableVertexAttribArray(1);

        GL30.glBindVertexArray(0);
    }

    int createDefaultTexture() {
        if (defaultTexture == 0) {
            defaultTexture = GL30.glGenTextures();
            GL30.glBindTexture(GL30.GL_TEXTURE_2D, defaultTexture);
            GL30.glTexImage2D(GL30.GL_TEXTURE_2D, 0, GL30.GL_RGBA8, 1, 1, 0, GL30.GL_RGBA, GL30.GL_UNSIGNED_BYTE, (java.nio.ByteBuffer)null);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MIN_FILTER, GL30.GL_NEAREST);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MAG_FILTER, GL30.GL_NEAREST);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_WRAP_S, GL30.GL_CLAMP_TO_EDGE);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_WRAP_T, GL30.GL_CLAMP_TO_EDGE);
            GL30.glBindTexture(GL30.GL_TEXTURE_2D, 0);
        }
        return defaultTexture;
    }

    void renderQuad() {
        if (quadVAO == 0) {
            FSRRenderer.LOGGER.warn("renderQuad: quadVAO not initialized, creating it now");
            createQuadVAO();
        }

        GL30.glBindVertexArray(quadVAO);
        GL30.glDrawElements(GL30.GL_TRIANGLES, 6, GL30.GL_UNSIGNED_INT, 0);
        GL30.glBindVertexArray(0);
    }

    int getDefaultTexture() {
        return defaultTexture;
    }

    int getQuadVAO() {
        return quadVAO;
    }

    void cleanup() {
        if (quadVAO != 0) {
            GL30.glDeleteVertexArrays(quadVAO);
            quadVAO = 0;
        }
        if (quadVBO != 0) {
            GL30.glDeleteBuffers(quadVBO);
            quadVBO = 0;
        }
        if (quadEBO != 0) {
            GL30.glDeleteBuffers(quadEBO);
            quadEBO = 0;
        }
        if (defaultTexture != 0) {
            GL30.glDeleteTextures(defaultTexture);
            defaultTexture = 0;
        }
    }
}
