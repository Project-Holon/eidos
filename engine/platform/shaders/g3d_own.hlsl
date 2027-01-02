// engine/platform/shaders/g3d_own.hlsl -- g3d.hlsl's fragment shader without
// the write of the depth, for the frames whose polygons all have their own z
// as their depth (plat_g3d.h, gpu_own_depth).  The GPU then leaves out hidden
// pixels before the shader runs.
//
// stages: fs

#define OWN_DEPTH_ONLY 1
#include "g3d.hlsl"
