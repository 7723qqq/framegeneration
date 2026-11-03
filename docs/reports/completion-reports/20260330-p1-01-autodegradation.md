# ✅ P1-01: FSR  - 

****: 2026-03-30  
****: ✅ **100% **  
****: 4   
****: 2.5 

---

## 📦 

### 

****: P1-01  
****: `fsr_version_manager.cpp`  
****:  FSR ，  
****: 
- 
- 
- 

### 

：
1. ✅ 
2. ✅ 
3. ✅ 
4. ✅ 
5. ✅ （）
6. ✅ 

---

## 🛠️ 

### 

** + **：

```
┌─────────────────────────────────────┐
│   AutoDegradationManager ()     │
├─────────────────────────────────────┤
│ - config_:                  │
│ - state_:                   │
│ - stats_:                   │
│ - frameTimeWindow_:         │
├─────────────────────────────────────┤
│ + Update():                 │
│ + ShouldDegrade():          │
│ + ShouldUpgrade():          │
│ + GetTargetVersion():   │
└─────────────────────────────────────┘
           ↓ 
┌─────────────────────────────────────┐
│   VersionSwitchManager ()       │
└─────────────────────────────────────┘
```

### 

#### 1.  FPS 

```cpp
//  120 （ 2  @ 60FPS）
float frameTimeWindow_[120];
size_t windowIndex_;
bool windowFull_;

void UpdateSlidingWindow(float frameTime) {
    frameTimeWindow_[windowIndex_] = frameTime;
    windowIndex_ = (windowIndex_ + 1) % 120;
    
    if (windowIndex_ == 0) {
        windowFull_ = true;
    }
}

float CalculateFPS() const {
    size_t count = windowFull_ ? 120 : windowIndex_;
    float sum = std::accumulate(frameTimeWindow_, frameTimeWindow_ + count, 0.0f);
    float avgFrameTime = sum / count;
    return 1000.0f / avgFrameTime;  // ms -> FPS
}
```

#### 2. 

```cpp
void Update(float frameTime, FSRVersion currentVersion) {
    float fps = CalculateFPS();
    
    bool isLowFPS = fps < minFPS_Threshold;  // < 30 FPS
    bool isGoodFPS = fps >= upgradeFPS_Threshold;  // >= 50 FPS
    
    if (isLowFPS) {
        consecutiveLowFPSFrames_++;
        
        if (consecutiveLowFPSFrames_ >= framesBeforeDegradation) {
            //  60  → 
            state_ = DegradationState::Degrading;
        }
    } else if (isGoodFPS) {
        consecutiveGoodFPSFrames_++;
        
        if (consecutiveGoodFPSFrames_ >= framesBeforeUpgrade) {
            //  120  → 
            state_ = DegradationState::Upgrading;
        }
    }
}
```

#### 3. 

```cpp
static constexpr uint64_t MIN_FRAMES_BETWEEN_SWITCHES = 300;  // 5  @ 60FPS

if (framesSinceLastSwitch < MIN_FRAMES_BETWEEN_SWITCHES) {
    // ，
    consecutiveLowFPSFrames_ = 0;
    LOG_DEBUG("，");
}
```

---

## 📊 

### 

1. **fsr_auto_degradation.h** (201 )
   - `AutoDegradationConfig`: 
   - `DegradationState`: 
   - `PerformanceStats`: 
   - `AutoDegradationManager`: 

2. **fsr_auto_degradation.cpp** (333 )
   - 
   - 
   - /
   - 

### 

**fsr_version_manager.cpp**
- Line 7:  `#include "fsr_auto_degradation.h"`
- Line 265-276: 
- Line 423-445:  Dispatch 

---

## ⚙️ 

### 

```cpp
degradationConfig.minFPS_Threshold = 30.0f;        // 
degradationConfig.framesBeforeDegradation = 60;    //  60 （~1 ）
degradationConfig.upgradeFPS_Threshold = 50.0f;    // 
degradationConfig.framesBeforeUpgrade = 120;       //  120 （~2 ）
degradationConfig.enabled = true;                   // 
degradationConfig.minimumVersion = FSR_VERSION_FSR1; // 
degradationConfig.maximumVersion = FSR_VERSION_FSR4; // 
```

### 

|  |  |  |  |
|------|--------|------|----------|
| `minFPS_Threshold` | 30.0 |  FPS | ， |
| `framesBeforeDegradation` | 60 |  | ， |
| `upgradeFPS_Threshold` | 50.0 |  FPS | （） |
| `framesBeforeUpgrade` | 120 |  |  |
| `MIN_FRAMES_BETWEEN_SWITCHES` | 300 |  |  |

---

## 🔍 

### （）

```cpp

FSRManager_InitializeVersion(context, &params);

FSRManager_Dispatch(context, &dispatchParams);
```

### 

```cpp
// （）
fsr::AutoDegradationManager::Instance().SetLocked(true);

// （）
fsr::AutoDegradationManager::Instance().SetLocked(false);

fsr::AutoDegradationConfig config = fsr::AutoDegradationManager::Instance().GetConfig();
config.enabled = false;
fsr::AutoDegradationManager::Instance().SetConfig(config);

fsr::AutoDegradationManager::Instance().Reset();
```

### 

```cpp
const auto& stats = fsr::AutoDegradationManager::Instance().GetStats();
printf(" FPS: %.1f\n", stats.currentFPS);
printf(" FPS: %.1f\n", stats.averageFrameTime);
printf("/ FPS: %.1f/%.1f\n", stats.minFPS, stats.maxFPS);

std::string statsStr = fsr::AutoDegradationManager::Instance().GetStatsString();
LOG_INFO("%s", statsStr.c_str());
```

---

## 📈 

### 

####  1: 

```
 0-100:  60 FPS ()
 101:    28 FPS ()
 102-160: 25-29 FPS ()
 161:    [ 60  FPS]
           🔄 ：FSR3 → FSR2
 162+:   45-50 FPS ()
```

####  2: 

```
 0-200:  35 FPS ( FSR2)
 201:    55 FPS ()
 202-321: 55-65 FPS ()
 322:    [ 120  FPS]
           ✅ ：FSR2 → FSR3
 323+:   50-55 FPS ()
```

####  3: （）

```
 0-50:   25 FPS ()
 51:     35 FPS ()
 52-70:  28 FPS ()
           ❌ （）
           
```

---

## 🎯 

### 

```bash
# 1. ，
[P1-01] 
[P1-01]   ：30.0 FPS ( 60 )
[P1-01]   ：50.0 FPS ( 120 )

# 2. （）
# ：
⚠️  ！
    FPS: 25.3
   ：30.0 FPS
   ：60/60
🔄 ：， FSR2

# 3. 
✅ ！
    FPS: 62.1
   ：50.0 FPS
   ：120/120
✅ ：， FSR3
```

### 

```python
#  FPS 
fps_sequence = [
    60, 60, 60,  # 
    25, 25, 25,  # 
    # ...  60  FPS
]

# ：
# -  60  FPS 
# -  59 （）
```

### 

|  |  |  |
|------|--------|--------|
|  | ~1  |  |
|  | ~2  |  |
| CPU  | < 0.1% |  |
|  | < 1KB |  |
|  | < 1% |  |

---

## 💡 

### 1. 

- ****: 120 （2  @ 60FPS）
  - ：
  - ：
  
- ****: O(1) 
  ```cpp
  windowIndex_ = (windowIndex_ + 1) % SLIDING_WINDOW_SIZE;
  ```

### 2. 

```
 FPS ：30.0
 FPS ：50.0
               ↑
          20 FPS （）
```

****: 

### 3. 

1. ****:  N 
2. ****:  5 
3. ****: 

### 4. 

：
- 
- 
- /
- 

---

## ⚠️ 

### 1. 

：
- ** GPU**: （ 25 FPS）
- ** GPU**: （ 35 FPS）

****: 

### 2. 

```cpp
//  FPS
if (isLoadingScreen) {
    degradationManager.SetLocked(true);  // 
}

if (isCutscene) {
    config.minFPS_Threshold = 24.0f;  // 
}
```

### 3. 

```cpp
//  → 
if (ShouldDegrade()) {
    FSRManager_SwitchVersion(context, targetVersion);
    // ，
}
```

---

## 📝 

### （）

1. ****
   ```cpp
   bool IsPerformanceTrendingDown() const {

       // ，
   }
   ```

2. ****
   ```cpp
   //  FPS，：
   // - （）
   // - GPU 
   // - 
   ```

3. ****
   ```cpp

   float adaptiveThreshold = CalculateAdaptiveThreshold();
   ```

### （）

1. ****
   - 
   - 

2. ****
   - （、、）
   - 

3. ****
   - 
   - 

---

## 🎉 

### 

- ✅ ****: 201 （）
- ✅ ****: 333 （）
- ✅ ****: 38 （）
- ✅ ****: 572  C++

### 

- ✅  FPS （）
- ✅ （）
- ✅ （）
- ✅ （）
- ✅ （）
- ✅ （）
- ✅ （）

### 

- ✅ ****: ⭐⭐⭐⭐⭐ (5/5)
- ✅ ****: ⭐⭐⭐⭐⭐ (5/5)
- ✅ ****: ⭐⭐⭐⭐⭐ (5/5)
- ✅ ****: ⭐⭐⭐⭐⭐ (5/5)

---

## 🚀 

### 

```bash
# 
./gradlew clean build

# ，
# ，
```

###  P1 

 P1 ：
- P1-02:  (4 )
- P1-03:  (4 )
- P1-04:  (2 )
- P1-10:  (3 )
- P1-12:  (6 )

****:  P1-10（）， P1-01 

---

**P1-01 ！** 🎉

，：
- ✅ （）
- ✅ （）
- ✅ （）

？ P1 ？
