package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.matrix.MatrixManager;

import java.nio.FloatBuffer;

/**
 * Matrix management facade - extracted from FSR3Native.MatrixFacade.
 * Delegates to {@link MatrixManager} for all operations.
 */
public final class NativeMatrix {

    public void setCurrentViewMatrix(FloatBuffer viewMatrix) {
        MatrixManager.setCurrentViewMatrix(viewMatrix);
    }

    public void setCurrentProjectionMatrix(FloatBuffer projMatrix) {
        MatrixManager.setCurrentProjectionMatrix(projMatrix);
    }

    public void setPreviousViewMatrix(FloatBuffer viewMatrix) {
        MatrixManager.setPreviousViewMatrix(viewMatrix);
    }

    public void setPreviousProjectionMatrix(FloatBuffer projMatrix) {
        MatrixManager.setPreviousProjectionMatrix(projMatrix);
    }

    public float[] getCurrentViewMatrix() {
        return MatrixManager.getCurrentViewMatrix();
    }

    public float[] getCurrentProjectionMatrix() {
        return MatrixManager.getCurrentProjectionMatrix();
    }

    public float[] getPreviousViewMatrix() {
        return MatrixManager.getPreviousViewMatrix();
    }

    public float[] getPreviousProjectionMatrix() {
        return MatrixManager.getPreviousProjectionMatrix();
    }
}
