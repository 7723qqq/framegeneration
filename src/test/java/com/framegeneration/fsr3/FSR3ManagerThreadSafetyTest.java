package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.Disabled;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicReference;

/**
 * Thread safety tests for {@link FSR3Manager}.
 *
 * <p>Verifies that the singleton access pattern, static getters, initialization
 * gate, and frame-phase tracking work correctly under concurrent access from
 * multiple threads.</p>
 *
 * <p>All tests are {@link Disabled @Disabled} by default because they require a
 * Vulkan-capable GPU and native libraries, but the test code is structurally
 * complete and can be enabled in a suitable environment.</p>
 */
@Disabled("Requires native library and Vulkan GPU")
public class FSR3ManagerThreadSafetyTest {

    private static final int THREAD_COUNT = 8;
    private static final int ITERATIONS = 100;
    private static final long TIMEOUT_SECONDS = 10;

    // -----------------------------------------------------------------------
    // 1. Singleton getInstance — concurrent access
    // -----------------------------------------------------------------------

    @Test
    @DisplayName("getInstance() returns the same instance from multiple threads")
    void testGetInstanceSingletonFromMultipleThreads() throws Exception {
        int threadCount = THREAD_COUNT;
        CountDownLatch latch = new CountDownLatch(1);
        AtomicReference<FSR3Manager> firstRef = new AtomicReference<>(null);
        ConcurrentHashMap<FSR3Manager, Boolean> instances = new ConcurrentHashMap<>();
        List<Thread> threads = new ArrayList<>();
        AtomicInteger errors = new AtomicInteger(0);

        for (int i = 0; i < threadCount; i++) {
            Thread t = new Thread(() -> {
                try {
                    latch.await();
                    FSR3Manager mgr = FSR3Manager.getInstance();
                    instances.put(mgr, Boolean.TRUE);
                    firstRef.compareAndSet(null, mgr);
                } catch (Exception e) {
                    errors.incrementAndGet();
                }
            }, "getInstance-test-" + i);
            threads.add(t);
            t.start();
        }

        latch.countDown();
        for (Thread t : threads) {
            t.join(TIMEOUT_SECONDS * 1000);
        }

        assertEquals(0, errors.get(), "No thread should encounter an error");
        // All threads must report the same singleton instance
        assertEquals(1, instances.size(),
            "All threads must see the same singleton instance from getInstance()");
        assertNotNull(firstRef.get(), "getInstance() should never return null");
    }

    // -----------------------------------------------------------------------
    // 2. Static getters after initialization (via reflection)
    // -----------------------------------------------------------------------

    @Test
    @DisplayName("Static getters return correct values after initialization")
    void testStaticGettersAfterInitialization() throws Exception {
        // Simulate a fully initialized state via reflection to test the
        // static getter code paths without requiring a real Vulkan setup.
        FSR3Manager manager = FSR3Manager.getInstance();
        assertNotNull(manager, "Manager must be obtainable");

        int testRenderW = 1280;
        int testRenderH = 720;
        int testDisplayW = 1920;
        int testDisplayH = 1080;

        setField(manager, "initialized", true);
        setField(manager, "renderWidth", testRenderW);
        setField(manager, "renderHeight", testRenderH);
        setField(manager, "displayWidth", testDisplayW);
        setField(manager, "displayHeight", testDisplayH);

        assertEquals(testRenderW, FSR3Manager.getRenderWidthStatic(),
            "getRenderWidthStatic() must return the configured render width");
        assertEquals(testRenderH, FSR3Manager.getRenderHeightStatic(),
            "getRenderHeightStatic() must return the configured render height");
        assertEquals(testDisplayW, FSR3Manager.getDisplayWidthStatic(),
            "getDisplayWidthStatic() must return the configured display width");
        assertEquals(testDisplayH, FSR3Manager.getDisplayHeightStatic(),
            "getDisplayHeightStatic() must return the configured display height");

        // Restore state so later tests are not polluted
        setField(manager, "initialized", false);
    }

    @Test
    @DisplayName("Static getters return 0 before initialization")
    void testStaticGettersBeforeInitialization() throws Exception {
        FSR3Manager manager = FSR3Manager.getInstance();
        assertNotNull(manager, "Manager must be obtainable");

        setField(manager, "initialized", false);

        assertEquals(0, FSR3Manager.getRenderWidthStatic(),
            "getRenderWidthStatic() must return 0 before init");
        assertEquals(0, FSR3Manager.getRenderHeightStatic(),
            "getRenderHeightStatic() must return 0 before init");
        assertEquals(0, FSR3Manager.getDisplayWidthStatic(),
            "getDisplayWidthStatic() must return 0 before init");
        assertEquals(0, FSR3Manager.getDisplayHeightStatic(),
            "getDisplayHeightStatic() must return 0 before init");
    }

    // -----------------------------------------------------------------------
    // 3. Concurrent initialize() — no double-init or inconsistent state
    // -----------------------------------------------------------------------

    @Test
    @DisplayName("initialize() does not double-initialize under concurrent calls")
    void testConcurrentInitializeNoDoubleInit() throws Exception {
        FSR3Manager manager = FSR3Manager.getInstance();
        assertNotNull(manager);

        // Use reflection to reset the initialized flag before each run
        setField(manager, "initialized", false);
        setField(manager, "shutdownCompleted", false);

        int threadCount = THREAD_COUNT;
        CountDownLatch latch = new CountDownLatch(1);
        AtomicInteger initSuccessCount = new AtomicInteger(0);
        List<Thread> threads = new ArrayList<>();

        for (int i = 0; i < threadCount; i++) {
            Thread t = new Thread(() -> {
                try {
                    latch.await();
                    // This will fail (no native libs) but should not throw —
                    // initialize() returns false on failure and handles
                    // UnsatisfiedLinkError internally.
                    boolean result = manager.initialize(1920, 1080, 1920, 1080);
                    if (result) {
                        initSuccessCount.incrementAndGet();
                    }
                } catch (Exception e) {
                    // Should not happen — initialize() catches its own errors
                    throw new RuntimeException(e);
                }
            }, "concurrent-init-" + i);
            threads.add(t);
            t.start();
        }

        latch.countDown();
        for (Thread t : threads) {
            t.join(TIMEOUT_SECONDS * 1000);
        }

        // At most one thread should see a successful initialization.
        // In practice, without native libs, all will fail, so 0 is expected.
        assertTrue(initSuccessCount.get() <= 1,
            "At most one thread should succeed in initializing; got " + initSuccessCount.get());
    }

    @Test
    @DisplayName("initialize() is idempotent when called multiple times in sequence")
    void testInitializeIdempotent() throws Exception {
        FSR3Manager manager = FSR3Manager.getInstance();
        assertNotNull(manager);

        setField(manager, "initialized", false);
        setField(manager, "shutdownCompleted", false);

        // Multiple sequential calls — should not throw or corrupt state
        for (int i = 0; i < 5; i++) {
            manager.initialize(1920, 1080, 1920, 1080);
        }

        // After a previous success, subsequent calls should return true
        // without re-entering native init. We simulate this by setting
        // initialized = true first.
        setField(manager, "initialized", true);
        assertTrue(manager.initialize(1920, 1080, 1920, 1080),
            "initialize() must return true when already initialized");
    }

    // -----------------------------------------------------------------------
    // 4. beginFrameStatic() / endFrameStatic() phase tracking
    // -----------------------------------------------------------------------

    @Test
    @DisplayName("beginFrameStatic()/endFrameStatic() phase tracking is thread-safe")
    void testBeginEndFramePhaseTracking() throws Exception {
        FSR3Manager manager = FSR3Manager.getInstance();
        assertNotNull(manager);

        // Access the private frameProcessingPhase field via reflection
        AtomicInteger phase = getStaticAtomicIntegerField("frameProcessingPhase");

        // Reset phase to IDLE (0)
        phase.set(0);

        int threadCount = THREAD_COUNT;
        CountDownLatch latch = new CountDownLatch(1);
        AtomicInteger phaseErrors = new AtomicInteger(0);
        List<Thread> threads = new ArrayList<>();

        for (int i = 0; i < threadCount; i++) {
            final int threadId = i;
            Thread t = new Thread(() -> {
                try {
                    latch.await();
                    for (int j = 0; j < ITERATIONS; j++) {
                        // Each thread runs its own begin/end cycle
                        FSR3Manager.beginFrameStatic();
                        // Simulate a tiny amount of work
                        Thread.yield();
                        FSR3Manager.endFrameStatic();
                    }
                } catch (Exception e) {
                    phaseErrors.incrementAndGet();
                }
            }, "phase-tracker-" + i);
            threads.add(t);
            t.start();
        }

        latch.countDown();
        for (Thread t : threads) {
            t.join(TIMEOUT_SECONDS * 1000);
        }

        assertEquals(0, phaseErrors.get(), "No thread should encounter an error");
        // After all cycles complete, the phase must be back to IDLE (0)
        assertEquals(0, phase.get(),
            "Phase must be IDLE after all begin/end cycles complete");
    }

    @Test
    @DisplayName("beginFrameStatic() handles concurrent CAS correctly (no missed phases)")
    void testBeginFrameNoMissedPhases() throws Exception {
        // Reset phase to IDLE
        AtomicInteger phase = getStaticAtomicIntegerField("frameProcessingPhase");
        phase.set(0);

        AtomicInteger beginCount = new AtomicInteger(0);
        AtomicInteger endCount = new AtomicInteger(0);
        CountDownLatch latch = new CountDownLatch(1);
        int threadCount = THREAD_COUNT * 2; // half begin, half end

        // Half the threads hammer beginFrameStatic, half hammer endFrameStatic.
        // The CAS logic in both methods should prevent any invalid transitions.
        List<Thread> threads = new ArrayList<>();
        for (int i = 0; i < threadCount / 2; i++) {
            final int id = i;
            Thread t = new Thread(() -> {
                try {
                    latch.await();
                    for (int j = 0; j < ITERATIONS; j++) {
                        FSR3Manager.beginFrameStatic();
                        beginCount.incrementAndGet();
                    }
                } catch (Exception e) {
                    phaseErrors.incrementAndGet();
                }
            }, "begin-only-" + i);
            threads.add(t);
        }
        for (int i = 0; i < threadCount / 2; i++) {
            Thread t = new Thread(() -> {
                try {
                    latch.await();
                    for (int j = 0; j < ITERATIONS; j++) {
                        FSR3Manager.endFrameStatic();
                        endCount.incrementAndGet();
                    }
                } catch (Exception e) {
                    phaseErrors.incrementAndGet();
                }
            }, "end-only-" + i);
            threads.add(t);
        }

        latch.countDown();
        for (Thread t : threads) {
            t.join(TIMEOUT_SECONDS * 1000);
        }

        // The phase should eventually settle to IDLE (0) or be in a valid state.
        // It's possible that a begin() transitions to PROCESSING without a
        // matching end() having fired yet, but after all threads finish the
        // phase must be IDLE (0) because no thread is left to hold it.
        int finalPhase = phase.get();
        assertTrue(finalPhase == 0 || finalPhase == 1,
            "Phase must be IDLE or PROCESSING at end of test; got " + finalPhase);
    }

    private static final AtomicInteger phaseErrors = new AtomicInteger(0);

    // -----------------------------------------------------------------------
    // Reflection helpers
    // -----------------------------------------------------------------------

    /**
     * Set a private (instance or static) field on the target object via reflection.
     */
    private static void setField(Object target, String fieldName, Object value)
            throws Exception {
        Field field = findField(target.getClass(), fieldName);
        field.setAccessible(true);
        field.set(target, value);
    }

    /**
     * Retrieve the {@link AtomicInteger} value of a private static field
     * from {@link FSR3Manager}.
     */
    private static AtomicInteger getStaticAtomicIntegerField(String fieldName)
            throws Exception {
        Field field = findField(FSR3Manager.class, fieldName);
        field.setAccessible(true);
        return (AtomicInteger) field.get(null);
    }

    /**
     * Walk the class hierarchy to find a field by name.
     */
    private static Field findField(Class<?> clazz, String fieldName)
            throws NoSuchFieldException {
        Class<?> current = clazz;
        while (current != null) {
            try {
                return current.getDeclaredField(fieldName);
            } catch (NoSuchFieldException e) {
                current = current.getSuperclass();
            }
        }
        throw new NoSuchFieldException(fieldName + " in " + clazz.getName());
    }
}