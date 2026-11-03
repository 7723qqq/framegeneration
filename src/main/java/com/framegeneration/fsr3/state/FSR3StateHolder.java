package com.framegeneration.fsr3.state;

import java.util.concurrent.atomic.AtomicReference;
import java.util.function.Function;

/**
 * Thread-safe holder for FSR3State.
 * State changes via atomic CAS operations (lock-free).
 */
public class FSR3StateHolder {
    private static final FSR3StateHolder INSTANCE = new FSR3StateHolder();

    private final AtomicReference<FSR3State> state = new AtomicReference<>(FSR3State.DEFAULT);

    public static FSR3StateHolder getInstance() { return INSTANCE; }

    /** Get current state snapshot (lock-free read). */
    public FSR3State get() { return state.get(); }

    /** Atomically update state using a transformation function. */
    public void update(Function<FSR3State, FSR3State> updater) {
        FSR3State current, next;
        do {
            current = state.get();
            next = updater.apply(current);
        } while (!state.compareAndSet(current, next));
    }

    /** Reset to default state. */
    public void reset() { state.set(FSR3State.DEFAULT); }

    private FSR3StateHolder() {}
}
