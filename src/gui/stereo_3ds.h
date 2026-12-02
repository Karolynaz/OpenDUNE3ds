/** @file src/gui/stereo_3ds.h Stereoscopic 3D tilted-tabletop & grounded-relief compositor for Nintendo 3DS. */

#ifndef STEREO_3DS_H
#define STEREO_3DS_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Split total stereo disparity (x_R - x_L) into asymmetric 1-px increments.
 *  Left eye draws at (wx - leftSub); Right eye draws at (wx + rightAdd). */
void Stereo3DS_SplitDisparity(int totalDisp, int *outLeftSub, int *outRightAdd);

/** Ground total disparity at 3DS top-screen Y (0..239): +12*slider at top horizon -> +2*slider at bottom. */
int  Stereo3DS_GroundDispAtY(int y3ds, float slider);

/** Unit body/marker total disparity at 3DS top-screen Y. */
int  Stereo3DS_GetUnitDispAtY(int y3ds, float slider);

/** Smoothed cursor total disparity matching underlying object / tilted tabletop depth. */
int  Stereo3DS_GetSmoothedCursorDisp(int16 cx, int16 cy, bool isGlassPlane, float slider);

void Stereo3DS_RenderBattlefield(uint8 *bufL, uint8 *bufR, float slider);

/* Pure LUT & compositor helpers exposed for host unit tests. */
void Stereo3DS_InitScaleLUT(void);
void Stereo3DS_MapDosX(int dosX, int *outWx, int *outW);
void Stereo3DS_CompositeSparseLayerPerRow(const uint8 *dosBuf, const int8 *dispPerRowY3ds, uint8 *bufL, uint8 *bufR);
void Stereo3DS_CompositePerPixelDisp(const uint8 *dosBuf, const int8 *dispBufDos, uint8 *bufL, uint8 *bufR);

#ifdef __cplusplus
}
#endif

#endif /* STEREO_3DS_H */
