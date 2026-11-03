package com.framegeneration.fsr3.glstate;

import com.framegeneration.fsr3.FSR3Logger;

/**
 * @brief GLStateValidator - validates GL state snapshot integrity for FSR3 pipeline.
 * @details Saves/restores GL state and periodically validates correctness.
 */
public class GLStateValidator {

    private static final String TAG = "GLStateValidator";

    private GLStateSnapshot currentSnapshot;
    private final boolean validationEnabled;
    private final int validationInterval;
    private int framesSinceLastValidation = 0;

    public GLStateValidator(boolean validationEnabled, int validationInterval) {
        this.validationEnabled = validationEnabled;
        this.validationInterval = validationInterval;
    }

    public void saveState() {
        currentSnapshot = new GLStateSnapshot();
        currentSnapshot.save();
        FSR3Logger.debug("[{}] GL state saved", TAG);
    }

    public void restoreState() {
        if (currentSnapshot != null) {
            currentSnapshot.restore();
            FSR3Logger.debug("[{}] GL state restored", TAG);

            if (validationEnabled && shouldValidate()) {
                validateState();
            }
        } else {
            FSR3Logger.warn("[{}] No state to restore", TAG);
        }
    }

    public void validateState() {
        if (currentSnapshot == null) {
            FSR3Logger.warn("[{}] No snapshot to validate", TAG);
            return;
        }

        if (!currentSnapshot.validate()) {
            FSR3Logger.error("[{}] State validation failed! {}", TAG, currentSnapshot.getSummary());
        } else {
            FSR3Logger.debug("[{}] State validation passed", TAG);
        }
    }

    private boolean shouldValidate() {
        framesSinceLastValidation++;
        if (framesSinceLastValidation >= validationInterval) {
            framesSinceLastValidation = 0;
            return true;
        }
        return false;
    }

    public GLStateSnapshot getCurrentSnapshot() { return currentSnapshot; }
    public void resetValidationCounter() { framesSinceLastValidation = 0; }
    public boolean isValidationEnabled() { return validationEnabled; }
    public int getValidationInterval() { return validationInterval; }
}
