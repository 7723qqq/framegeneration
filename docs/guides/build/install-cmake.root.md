#  CMake - Install CMake

## Windows 

###  1:  Chocolatey ()
```powershell
choco install cmake -y
```

###  2: 
1.  https://cmake.org/download/
2.  **Windows x64 Installer** (：cmake-3.x.x-windows-x86_64.msi)
3. ， "Add CMake to system PATH"
4. : `cmake --version`

###  3:  Microsoft Store
```powershell
winget install Kitware.CMake
```

## 

```bash
cmake --version
# ：cmake version 3.28.0
```

##  ()

 `C:\Program Files\CMake\bin`  PATH :

```powershell
$env:Path += ";C:\Program Files\CMake\bin"
# :
[Environment]::SetEnvironmentVariable("Path", $env:Path + ";C:\Program Files\CMake\bin", [EnvironmentVariableTarget]::Machine)
```

## 

 CMake ，:

```bash
cd "D:\\framegeneration"
python build_fsr3.py
```
