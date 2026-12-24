# AGENT ORIENTATION & HANDOFF NOTES (`2026-10-24`)

See also the root orientation file at [`<repo-root>\AGENT_ORIENTATION_AND_PROJECT_CONTEXT.md`](../AGENT_ORIENTATION_AND_PROJECT_CONTEXT.md).

## Quick Summary for Future Sessions
1. **Hardware**:
   - **CPU**: `AMD Ryzen 9 7940HS` (`8C/16T`, `16 MB` L3 cache, AVX2/FMA3/AVX-512).
   - **GPU**: `NVIDIA GeForce RTX 4060 Laptop GPU` (`Ada Lovelace sm_89`, `24 SMs / 3,072 CUDA cores`, **`32 MB` L2 cache**, `8 GB` GDDR6, `C:\Windows\System32\nvcuda.dll` available for zero-SDK native CUDA PTX).
2. **Compiler**:
   - `C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat`
3. **What Was Built in `NEW_FOR_REVIEW_2026_10_24/`**:
   - `01_Money_Date_And_Formula_System/` (`28/28` tests passing)
   - `02_Daily_Simulation_And_Solvency_Engine/` (`23/23` tests passing, 0c double-entry drift)
   - `03_Region_Rename_And_Table_Readers/` (`15/15` tests passing)
   - `04_Interactive_Sim_Sandboxes/` (`Sector12_Expedition_Group7_Simulator.html`, `DoubleEntry_50AI_Macro_Laboratory.html`)
   - `05_Mini_Economy_Math_SoA_And_SIMD/` (`MiniEconomySoA_SIMD.h`, `benchmark_mini_economy_simd.cpp`, `benchmark_nvidia_cuda_rtx4060.cpp`, `benchmark_gpu_compute_d3d11.cpp`, `economy_compute_godot4.glsl`, `Godot4_GPUEconomyRunner.gd`, `Interactive_Apples_To_Macro_Visualizer.html`, and 3 in-depth markdown encyclopedias/guides).
