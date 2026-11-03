FSR4 Model File Placeholder
===========================

This directory should contain the FSR4 INT8 model file for non-RDNA4 GPU support.

How to obtain the model:
-------------------------

Method 1: From OptiScaler releases
1. Visit: https://github.com/optiscaler/OptiScaler/releases
2. Download the latest OptiScaler.7z or OptiScaler.zip
3. Extract and find the fsr4_model.bin file
4. Copy it to this directory

Method 2: Direct download (if available)
- The model may be included in OptiScaler releases as a separate file

Method 3: From FSR4 community sources
- Check the OptiScaler wiki for alternative download links

File Requirements:
------------------
- Filename: fsr4_model.bin
- Size: Typically 50-100MB
- Format: Binary model weights for INT8 inference

Notes:
------
- RDNA4 GPUs (RX 9000 series) use the driver-embedded FSR4 model
- Non-RDNA4 GPUs (RX 6000/7000 series, NVIDIA) need this community model
- The model is used for ONNX inference fallback when native FSR4 is unavailable

Alternative Fallback:
---------------------
If no model is available, the system will automatically fall back to:
1. FSR 3.1 (compute shader based)
2. FSR 2.2 (temporal upscaling)
