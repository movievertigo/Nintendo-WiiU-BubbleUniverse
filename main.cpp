#include <gx2/draw.h>
#include <gx2/mem.h>
#include <gx2r/draw.h>
#include <whb/file.h>
#include <whb/gfx.h>
#include <whb/log.h>
#include <whb/log_udp.h>
#include <whb/proc.h>
#include <coreinit/memory.h>
#include <coreinit/memdefaultheap.h>
#include <vpad/input.h>
#include <cmath>
#include <thread>

const int tvTextureWidth = 1920;
const int tvTextureHeight = 1080;
const int drcTextureWidth = 854;
const int drcTextureHeight = 480;
const int threadCount = 3;
const float panSpeed = 0.01f;
const float zoomSpeed = 0.01f;
const float animAccel = 0.000005f;

const int CURVECOUNT = 256;
const int CURVESTEP = 4;
const int ITERATIONS = 256;

const float ANG1INC = CURVESTEP * 2 * M_PI / 235;
const float ANG2INC = CURVESTEP;
const float INITSCALE = 0.25f;
const float INITANIMSPEED = 0.0001f;


const float positions[] =  { -1.0f,-1.0f, 1.0f,-1.0f, 1.0f,1.0f, -1.0f,1.0f };
const float uvs[] = { 0.0f,1.0f, 1.0f,1.0f, 1.0f,0.0f, 0.0f,0.0f };

GX2RBuffer posBuffer = {}, uvBuffer = {};
GX2Texture tvTexture = {}; GX2Texture drcTexture = {};
WHBGfxShaderGroup group = {}; GX2Sampler sampler = {};

float animTime = 0.0f;
float animSpeed = INITANIMSPEED;
float oldSpeed = 0.0f;
float xOffset = 0.0f;
float yOffset = 0.0f;
float scale = INITSCALE;
int highlighted = -1;
uint32_t* tvImageBuffer;
uint32_t* drcImageBuffer;
VPADStatus vpadStatus;
VPADReadError vpadError;
std::thread threads[threadCount];

void InitShaders()
{
    char* gshFileData = WHBReadWholeFile("/vol/content/shader.gsh", NULL);
    WHBGfxLoadGFDShaderGroup(&group, 0, gshFileData);
    WHBGfxInitShaderAttribute(&group, "pos", 0, 0, GX2_ATTRIB_FORMAT_FLOAT_32_32);
    WHBGfxInitShaderAttribute(&group, "uv_in", 1, 0, GX2_ATTRIB_FORMAT_FLOAT_32_32);
    WHBGfxInitFetchShader(&group);
    WHBFreeWholeFile(gshFileData);
}
    
void InitAttributeBuffers()
{
    posBuffer.flags = GX2R_RESOURCE_BIND_VERTEX_BUFFER | GX2R_RESOURCE_USAGE_CPU_WRITE | GX2R_RESOURCE_USAGE_GPU_READ;
    posBuffer.elemSize = 8;
    posBuffer.elemCount = 4;
    GX2RCreateBuffer(&posBuffer);
    memcpy(GX2RLockBufferEx(&posBuffer, GX2R_RESOURCE_BIND_NONE), positions, posBuffer.elemSize * posBuffer.elemCount);
    GX2RUnlockBufferEx(&posBuffer, GX2R_RESOURCE_BIND_NONE);

    uvBuffer.flags = GX2R_RESOURCE_BIND_VERTEX_BUFFER | GX2R_RESOURCE_USAGE_CPU_WRITE | GX2R_RESOURCE_USAGE_GPU_READ;
    uvBuffer.elemSize = 8;
    uvBuffer.elemCount = 4;
    GX2RCreateBuffer(&uvBuffer);
    memcpy(GX2RLockBufferEx(&uvBuffer, GX2R_RESOURCE_BIND_NONE), uvs, uvBuffer.elemSize * uvBuffer.elemCount);
    GX2RUnlockBufferEx(&uvBuffer, GX2R_RESOURCE_BIND_NONE);
}

void InitTextures()
{
    tvTexture.surface.width    = tvTextureWidth;
    tvTexture.surface.height   = tvTextureHeight;
    tvTexture.surface.depth    = 1;
    tvTexture.surface.dim      = GX2_SURFACE_DIM_TEXTURE_2D;
    tvTexture.surface.format   = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    tvTexture.surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
    tvTexture.viewNumSlices    = 1;
    tvTexture.compMap          = 0x00010203;
    GX2CalcSurfaceSizeAndAlignment(&tvTexture.surface);
    GX2InitTextureRegs(&tvTexture);
    tvTexture.surface.image = MEMAllocFromDefaultHeapEx(tvTexture.surface.imageSize, tvTexture.surface.alignment);

    drcTexture.surface.width    = drcTextureWidth;
    drcTexture.surface.height   = drcTextureHeight;
    drcTexture.surface.depth    = 1;
    drcTexture.surface.dim      = GX2_SURFACE_DIM_TEXTURE_2D;
    drcTexture.surface.format   = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    drcTexture.surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
    drcTexture.viewNumSlices    = 1;
    drcTexture.compMap          = 0x00010203;
    GX2CalcSurfaceSizeAndAlignment(&drcTexture.surface);
    GX2InitTextureRegs(&drcTexture);
    drcTexture.surface.image = MEMAllocFromDefaultHeapEx(drcTexture.surface.imageSize, drcTexture.surface.alignment);
}

void Render()
{
    WHBGfxBeginRender();

    WHBGfxBeginRenderTV();
    WHBGfxClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    GX2SetFetchShader(&group.fetchShader);
    GX2SetVertexShader(group.vertexShader);
    GX2SetPixelShader(group.pixelShader);
    GX2RSetAttributeBuffer(&posBuffer, 0, posBuffer.elemSize, 0);
    GX2RSetAttributeBuffer(&uvBuffer, 1, uvBuffer.elemSize, 0);

    GX2SetPixelTexture(&tvTexture, group.pixelShader->samplerVars[0].location);
    GX2SetPixelSampler(&sampler, group.pixelShader->samplerVars[0].location);

    GX2DrawEx(GX2_PRIMITIVE_MODE_QUADS, 4, 0, 1);
    WHBGfxFinishRenderTV();

    WHBGfxBeginRenderDRC();
    WHBGfxClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    GX2SetFetchShader(&group.fetchShader);
    GX2SetVertexShader(group.vertexShader);
    GX2SetPixelShader(group.pixelShader);
    GX2RSetAttributeBuffer(&posBuffer, 0, posBuffer.elemSize, 0);
    GX2RSetAttributeBuffer(&uvBuffer, 1, uvBuffer.elemSize, 0);

    GX2SetPixelTexture(&drcTexture, group.pixelShader->samplerVars[0].location);
    GX2SetPixelSampler(&sampler, group.pixelShader->samplerVars[0].location);

    GX2DrawEx(GX2_PRIMITIVE_MODE_QUADS, 4, 0, 1);
    WHBGfxFinishRenderDRC();

    WHBGfxFinishRender();
}

void BubbleUniverse(int thread)
{
    double tvXOrigin = tvTextureWidth/2 + xOffset*tvTextureHeight;
    double tvYOrigin = tvTextureHeight/2 + yOffset*tvTextureHeight;
    double drcXOrigin = drcTextureWidth/2 + xOffset*drcTextureHeight;
    double drcYOrigin = drcTextureHeight/2 + yOffset*drcTextureHeight;
    double ang1Start = animTime + ANG1INC*thread;
    double ang2Start = animTime + ANG2INC*thread;
    for (int i = CURVESTEP*thread; i < CURVECOUNT; i += CURVESTEP*threadCount)
    {
        if (i == highlighted || highlighted < 0)
        {
            int red = (256 * i) / CURVECOUNT;
            double x = 0, y = 0;
            for (int j = 0; j < ITERATIONS; ++j)
            {
                int green = (256 * j) / ITERATIONS;
                int blue = 255 - (red + green) / 2;
                int col = (red << 24) | (green << 16) | (blue << 8);

                double ang1 = ang1Start + x;
                double ang2 = ang2Start + y;
                x = sin(ang1) + sin(ang2);
                y = cos(ang1) + cos(ang2);
                int px = (int)(tvXOrigin + x * scale * tvTextureHeight);
                int py = (int)(tvYOrigin + y * scale * tvTextureHeight);
                if (px >= 1 && px < tvTextureWidth-1 && py >= 1 && py < tvTextureHeight-1)
                {
                    tvImageBuffer[py * tvTexture.surface.pitch + px] = col;
                    tvImageBuffer[py * tvTexture.surface.pitch + px+1] = col;
                    tvImageBuffer[py * tvTexture.surface.pitch + px-1] = col;
                    tvImageBuffer[(py+1) * tvTexture.surface.pitch + px] = col;
                    tvImageBuffer[(py-1) * tvTexture.surface.pitch + px] = col;
                }
                px = (int)(drcXOrigin + x * scale * drcTextureHeight);
                py = (int)(drcYOrigin + y * scale * drcTextureHeight);
                if (px >= 1 && px < drcTextureWidth-1 && py >= 1 && py < drcTextureHeight-1)
                {
                    drcImageBuffer[py * drcTexture.surface.pitch + px] = col;
                    drcImageBuffer[py * drcTexture.surface.pitch + px+1] = col;
                    drcImageBuffer[py * drcTexture.surface.pitch + px-1] = col;
                    drcImageBuffer[(py+1) * drcTexture.surface.pitch + px] = col;
                    drcImageBuffer[(py-1) * drcTexture.surface.pitch + px] = col;
                }
            }
        }

        ang1Start += ANG1INC * threadCount;
        ang2Start += ANG2INC * threadCount;
    }
}

int FindFocusedCurve()
{
    float tvXOrigin = tvTextureWidth/2 + xOffset*tvTextureHeight;
    float tvYOrigin = tvTextureHeight/2 + yOffset*tvTextureHeight;
    float ang1Start = animTime;
    float ang2Start = animTime;
    int focusedCurve = 0;
    float bestScore = 0;
    for (int i = 0; i < CURVECOUNT; i += CURVESTEP)
    {
        float score = 0;
        float x = 0, y = 0;
        for (int j = 0; j < ITERATIONS; ++j)
        {
            float ang1 = ang1Start + x;
            float ang2 = ang2Start + y;
            x = sin(ang1) + sin(ang2);
            y = cos(ang1) + cos(ang2);
            int px = (int)(tvXOrigin + x * scale * tvTextureHeight);
            int py = (int)(tvYOrigin + y * scale * tvTextureHeight);
            if (px >= 0 && px < tvTextureWidth && py >= 0 && py < tvTextureHeight)
            {
                score += 1.0f / (1.0f + (px - tvTextureWidth / 2) * (px - tvTextureWidth / 2) + (py - tvTextureHeight / 2) * (py - tvTextureHeight / 2));
            }
        }

        if (score > bestScore)
        {
            bestScore = score;
            focusedCurve = i;
        }

        ang1Start += ANG1INC;
        ang2Start += ANG2INC;
    }

    return focusedCurve;
}

void Controls()
{
    VPADRead(VPAD_CHAN_0, &vpadStatus, 1, &vpadError);
    if (vpadError == VPAD_READ_SUCCESS)
    {
        float modifier = 1.0f;
        if (vpadStatus.hold & VPAD_BUTTON_R) { modifier *= 0.1f; }
        if (vpadStatus.hold & VPAD_BUTTON_L) { modifier *= 0.01f; }
        xOffset -= vpadStatus.leftStick.x * panSpeed * modifier;
        yOffset += vpadStatus.leftStick.y * panSpeed * modifier;
        animSpeed += vpadStatus.rightStick.x * animAccel * modifier;
        if (vpadStatus.hold & VPAD_BUTTON_UP) { yOffset += panSpeed * modifier; }
        if (vpadStatus.hold & VPAD_BUTTON_DOWN) { yOffset -= panSpeed * modifier; }
        if (vpadStatus.hold & VPAD_BUTTON_LEFT) { xOffset += panSpeed * modifier; }
        if (vpadStatus.hold & VPAD_BUTTON_RIGHT) { xOffset -= panSpeed * modifier; }
        if (vpadStatus.hold & VPAD_BUTTON_A) { scale *= 1 + zoomSpeed * modifier; xOffset *= 1 + zoomSpeed * modifier; yOffset *= 1 + zoomSpeed * modifier; }
        if (vpadStatus.hold & VPAD_BUTTON_B) { scale /= 1 + zoomSpeed * modifier; xOffset /= 1 + zoomSpeed * modifier; yOffset /= 1 + zoomSpeed * modifier; }
        if (vpadStatus.trigger & VPAD_BUTTON_PLUS) { if (animSpeed == 0.0f) { animSpeed = oldSpeed; } else { oldSpeed = animSpeed; animSpeed = 0.0f; } }
        if (vpadStatus.trigger & VPAD_BUTTON_MINUS) { xOffset = 0.0f; yOffset = 0.0f; scale = INITSCALE; animSpeed = INITANIMSPEED; animTime = 0.0f; highlighted = -1; }
        if (vpadStatus.trigger & VPAD_BUTTON_ZR)
        {
            if (vpadStatus.hold & VPAD_BUTTON_ZL)
            {
                highlighted = -1;
            }
            else if (highlighted == -1)
            {
                highlighted = FindFocusedCurve();
            }
            else
            {
                highlighted = (highlighted + CURVESTEP) % CURVECOUNT;
            }
        }
        if (vpadStatus.trigger & VPAD_BUTTON_ZL)
        {
            if (vpadStatus.hold & VPAD_BUTTON_ZR)
            {
                highlighted = -1;
            }
            else if (highlighted == -1)
            {
                highlighted = FindFocusedCurve();
            }
            else
            {
                highlighted = (CURVECOUNT + highlighted - CURVESTEP) % CURVECOUNT;
            }
        }
    }
}

void ClearTextures(int thread)
{
    int start = (thread * tvTexture.surface.imageSize) / threadCount;
    int end = ((thread + 1) * tvTexture.surface.imageSize) / threadCount;
    OSBlockSet((char*)tvImageBuffer + start, 0, end - start);

    start = (thread * drcTexture.surface.imageSize) / threadCount;
    end = ((thread + 1) * drcTexture.surface.imageSize) / threadCount;
    OSBlockSet((char*)drcImageBuffer + start, 0, end - start);
}

void WaitForThreads()
{
    for (int i = 0; i < threadCount; ++i)
    {
        threads[i].join();
    }
}

int main(int argc, char **argv)
{
    WHBLogUdpInit();
    WHBProcInit();
    WHBGfxInit();

    InitShaders();
    InitAttributeBuffers();
    InitTextures();

    GX2InitSampler(&sampler, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_LINEAR);

    tvImageBuffer = (uint32_t*)tvTexture.surface.image;
    drcImageBuffer = (uint32_t*)drcTexture.surface.image;

    uint32_t oldTime = OSTicksToMilliseconds(OSGetTime());
    while (WHBProcIsRunning())
    {
        uint32_t newTime = OSTicksToMilliseconds(OSGetTime());
        uint32_t deltaTime = newTime - oldTime;
        oldTime = newTime;
        animTime += animSpeed * deltaTime;

        for (int i = 0; i < threadCount; ++i) { threads[i] = std::thread(ClearTextures, i);}
        WaitForThreads();

        for (int i = 0; i < threadCount; ++i) { threads[i] = std::thread(BubbleUniverse, i); }
        WaitForThreads();

        GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, tvTexture.surface.image, tvTexture.surface.imageSize);
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, drcTexture.surface.image, drcTexture.surface.imageSize);

        Render();

        Controls();

        uint32_t endTime = OSTicksToMilliseconds(OSGetTime());
        WHBLogPrintf("Frame:%d ms", endTime - oldTime);
    }

    MEMFreeToDefaultHeap(tvTexture.surface.image);
    MEMFreeToDefaultHeap(drcTexture.surface.image);
    GX2RDestroyBufferEx(&posBuffer, GX2R_RESOURCE_BIND_NONE);
    GX2RDestroyBufferEx(&uvBuffer, GX2R_RESOURCE_BIND_NONE);
    WHBGfxShutdown();
    WHBProcShutdown();
    WHBLogUdpDeinit();

    return 0;
}
