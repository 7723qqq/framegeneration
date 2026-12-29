package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeMatrix;
import java.nio.FloatBuffer;

class FSR3NativeMatrixFacade {
    private static final NativeMatrix IMPL = new NativeMatrix();

    public static void setCurrentViewMatrix(FloatBuffer viewMatrix) { IMPL.setCurrentViewMatrix(viewMatrix); }
    public static void setCurrentProjectionMatrix(FloatBuffer projMatrix) { IMPL.setCurrentProjectionMatrix(projMatrix); }
    public static void setPreviousViewMatrix(FloatBuffer viewMatrix) { IMPL.setPreviousViewMatrix(viewMatrix); }
    public static void setPreviousProjectionMatrix(FloatBuffer projMatrix) { IMPL.setPreviousProjectionMatrix(projMatrix); }
    public static float[] getCurrentViewMatrix() { return IMPL.getCurrentViewMatrix(); }
    public static float[] getCurrentProjectionMatrix() { return IMPL.getCurrentProjectionMatrix(); }
    public static float[] getPreviousViewMatrix() { return IMPL.getPreviousViewMatrix(); }
    public static float[] getPreviousProjectionMatrix() { return IMPL.getPreviousProjectionMatrix(); }
}
