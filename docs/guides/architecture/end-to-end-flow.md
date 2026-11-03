# End-to-End Code Flow

- ：、，（），。
- ： Java/C++ ，。

## 
- ： Windows  scripts/run_e2e_flow.ps1。 Gradle  Java 、 CMake  C/C++， ConsoleApplication1.exe 。
- ： logs/e2e_flow.log，。，。
- ： PowerShell、Gradle/Gradle Wrapper、Java JDK、CMake  C/C++ （ MSVC、Make ，）。

-## 
- 。
- （ Windows  PowerShell ）：
  - powershell -ExecutionPolicy ByPass -File .\scripts\run_e2e_flow.ps1
- ：end_to_end_flow/flow_runner.py  Windows/Linux/macOS ， end_to_end_flow/flow_config.json 。
- :
  - （ Python 3.x）：
    - python3 end_to_end_flow/flow_runner.py
    -  Windows  python end_to_end_flow/flow_runner.py
- ， end_to_end_flow/flow_config.json。
- ：logs/e2e_flow.log  flow_summary.json（ flow_runner.py ）。

## 
- Java ： gradlew.bat， Gradle Wrapper ； Gradle（）。
- CMake ： CMakeLists.txt，， out\build_e2e。
- ： ConsoleApplication1.exe，，。
- ：，， CI 。

## 
- ，。
- ，。
-  CI ， GitHub Actions/CI ，。

## 
- ，“/”。
- （Windows/Linux/Mac），。
- （、），。
