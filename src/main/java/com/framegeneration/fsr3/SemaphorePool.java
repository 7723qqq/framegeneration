package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.locks.ReentrantLock;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * @brief SemaphorePool component for framegeneration
 * @details Provides functionality for the SemaphorePool module.
 */
public class SemaphorePool {
    private static final Logger LOGGER = LoggerFactory.getLogger("SemaphorePool");

    private static final int DEFAULT_POOL_SIZE = 16;

    private final int poolSize;
    private final long[] semaphoreValues;
    private final boolean[] inUse;

    private final AtomicInteger nextIndex = new AtomicInteger(0);

    private final ReentrantLock poolLock = new ReentrantLock();

    private final AtomicInteger acquireCount = new AtomicInteger(0);
    private final AtomicInteger releaseCount = new AtomicInteger(0);
    private final AtomicInteger peakUsage = new AtomicInteger(0);

    public SemaphorePool(int size) {
        if (size < 3) {
            throw new IllegalArgumentException(" 3（）");
        }

        this.poolSize = size;
        this.semaphoreValues = new long[size];
        this.inUse = new boolean[size];

        for (int i = 0; i < size; i++) {
            semaphoreValues[i] = 0;
            inUse[i] = false;
        }

        LOGGER.info("：size={}", size);
    }

    public SemaphorePool() {
        this(DEFAULT_POOL_SIZE);
    }

    public long acquire() {
        poolLock.lock();
        try {
            int startIndex = nextIndex.get();
            int targetIndex = -1;

            for (int i = 0; i < poolSize; i++) {
                int index = (startIndex + i) % poolSize;
                if (!inUse[index]) {
                    targetIndex = index;
                    break;
                }
            }

            if (targetIndex == -1) {
                LOGGER.error("Semaphore pool exhausted: all {} semaphores in use, cannot acquire. " +
                             "Consider increasing pool size.", poolSize);
                return -1;
            }

            inUse[targetIndex] = true;

            semaphoreValues[targetIndex]++;
            long value = semaphoreValues[targetIndex];

            nextIndex.set((targetIndex + 1) % poolSize);

            acquireCount.incrementAndGet();
            updatePeakUsage();

            LOGGER.debug("：index={}, value={}, poolSize={}, inUse={}",
                        targetIndex, value, poolSize, countInUse());

            return value;

        } finally {
            poolLock.unlock();
        }
    }

    public void release(long value) {
        if (value == -1) {
            return;
        }
        poolLock.lock();
        try {
            for (int i = 0; i < poolSize; i++) {
                if (semaphoreValues[i] == value && inUse[i]) {
                    inUse[i] = false;
                    releaseCount.incrementAndGet();

                    LOGGER.debug("：index={}, value={}", i, value);
                    return;
                }
            }

            LOGGER.warn("：value={}", value);

        } finally {
            poolLock.unlock();
        }
    }

    public int countInUse() {
        poolLock.lock();
        try {
            int count = 0;
            for (boolean b : inUse) {
                if (b) count++;
            }
            return count;
        } finally {
            poolLock.unlock();
        }
    }

    public int getPoolSize() {
        return poolSize;
    }

    public int getAvailableCount() {
        poolLock.lock();
        try {
            return poolSize - countInUse();
        } finally {
            poolLock.unlock();
        }
    }

    public String getStatistics() {
        return String.format(
            "SemaphorePool[poolSize=%d, inUse=%d, available=%d, acquires=%d, releases=%d, peak=%d]",
            poolSize,
            countInUse(),
            getAvailableCount(),
            acquireCount.get(),
            releaseCount.get(),
            peakUsage.get()
        );
    }

    private void updatePeakUsage() {
        int current = countInUse();
        int peak = peakUsage.get();
        while (current > peak) {
            if (peakUsage.compareAndSet(peak, current)) {
                break;
            }
            peak = peakUsage.get();
        }
    }

    public void reset() {
        poolLock.lock();
        try {
            for (int i = 0; i < poolSize; i++) {
                inUse[i] = false;
                semaphoreValues[i] = 0;
            }
            nextIndex.set(0);
            acquireCount.set(0);
            releaseCount.set(0);
            peakUsage.set(0);

            LOGGER.info("Semaphore pool reset: all slots cleared, counters zeroed");
        } finally {
            poolLock.unlock();
        }
    }

    public void destroy() {
        reset();
        LOGGER.info("Semaphore pool destroyed");
    }
}
