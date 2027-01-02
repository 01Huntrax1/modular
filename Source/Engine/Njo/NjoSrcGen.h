// Erzeugt von tools/njo/transpile.py aus patch_fx/Eisenpuls_Synth.cmajor (Njohrr FX). Nicht von Hand aendern.
#pragma once
#include "NjoPrelude.h"
namespace njofx {
using namespace njom;
struct SeqS   
    {
        float ph;     
        float idx;    
        float dir;    
        float v;      
    };
struct Voice
    {
        int     noteNumber;
        int     omask;        
        int     osrc;         
        int     stage;        
        int     age;
        float   curFreq;
        float   targetFreq;
        LArr<double, 8> synPos;   
        LArr<double, 128> wtUPh;   
        LArr<float, 32> wtDcS;    
        LArr<float, 8> fmPrev;   
        LArr<float, 8> tzPh;     
        LArr<float, 8> pdPh;     
        LArr<float, 8> fenv;     
        LArr<int, 8> fstage;   
        LArr<float, 16> menv;       
        LArr<double, 16> lfoPh;    
        LArr<float, 16> lfoV;       
        LArr<float, 16> lfoAge;     
        LArr<float, 16> frqT;       
        LArr<float, 16> frqV;       
        LArr<SeqS, 16> seqS;       
        LArr<float, 16> lfoSh;      
        LArr<float, 16> lfoSm;      
        LArr<float, 16> lfoJ;       
        LArr<int, 16> mstage;     
        LArr<float, 32> exT;        
        LArr<float, 32> exQ;        
        LArr<float, 32> exL;        
        LArr<int, 32> exSub;      
        LArr<int, 32> exPrev;     
        LArr<int, 16> vmNode;     
        LArr<int, 16> rS;         
        LArr<float, 16> rV;         
        LArr<float, 16> rPrev;      
        LArr<float, 16> rTgt;       
        LArr<float, 16> rPh;        
        LArr<int, 16> vmFlag;     
        LArr<float, 16> vmT;        
        LArr<float, 16> vmFrom;     
        float   env;
        float   penv;
        float   velGain;
        float   velRaw;
        float   modRand;      
        LArr<float, 256> fx;       
        LArr<float, 24576> fdl;     
        LArr<float, 1024> wfs;      
        LArr<float, 512> wfg;      
        LArr<float, 512> wft;      
        LArr<int, 16> wfc;      
        LArr<float, 4096> phs;      
        
        LArr<float, 512> jps;    
        
        
        LArr<float, 1024> grs;    
        
        
        LArr<float, 4096> ads;    
        
        
        LArr<float, 4096> sps;    
        
        
        LArr<float, 1024> sfl;    
        
        
        LArr<float, 2048> bps;    
        LArr<float, 131072> bpd;    
        
        
        LArr<float, 1024> sws;    
        
        int     fdlW;         
        bool    active;
    };
struct NjoSrcCore : NjoBase {
float noteHz (int n) const { return 440.0f * std::pow (2.0f, (n - 69) / 12.0f); }
Arr<int, 128> oscOrd;
Arr<int, 128> oscSeq;
Arr<float, 2048> vmod;
Arr<Voice, 1> voices;
int noiseState = 12345;
Arr<float, 512> op;
Arr<bool, 8> wtHas;
Arr<int, 8> wtLen;
Arr<float, 524288> wtBuf;
Arr<float, 1048576> wtMip;
Arr<float, 128> wtP;
Arr<bool, 8> wtBuilding;
Arr<int, 8> wtFr;
Arr<int, 8> wtBFl;
Arr<int, 8> wtBNext;
int           wtBCtr;
Arr<float, 4096> wtTmpA;
Arr<float, 4096> wtTmpB;
Arr<float, 15> wtHalfBand {{ 0.31697223f, -0.10214896f, 0.05726337f, -0.03690093f, 0.02496968f, -0.01710855f, 0.01163983f,
                                  -0.00776114f, 0.00501722f, -0.00311017f, 0.00182326f, -0.00098904f, 0.00047623f, -0.00018437f,
                                  0.00004118f }};
Arr<bool, 8> smpHas;
Arr<int, 8> smpLen;
Arr<float, 524288> smpBuf;
Arr<float, 262144> gUniBuf;
Arr<int, 64> gUniPos;
Arr<float, 1024> gUniPh;
Arr<int, 8> uniCnt;
Arr<float, 128> uniRatio;
Arr<float, 128> uniCents;
Arr<float, 128> uniGL;
Arr<float, 128> uniGR;
Arr<float, 6> wtAlias;
Arr<float, 128> terP;
Arr<float, 16> trLo {{ -1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.25f, 0.0f, 0.0f, 0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, -1.0f }};
Arr<float, 16> trHi {{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 8.0f, 1.0f, 1.0f, 20.0f, 1.0f, 11.0f, 1.0f, 1.0f, 1.0f, 16.0f, 1.0f }};
Arr<float, 16> trLog {{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }};
Arr<float, 128> jpP;
Arr<float, 16> jpLo {{ 0.0f, 0.05f, 0.0f, 0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }};
Arr<float, 16> jpHi {{ 8.0f, 0.95f, 1.0f, 20.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }};
Arr<float, 7> jpOff {{ -0.11002313f, -0.06288439f, -0.01952356f, 0.0f, 0.01991221f, 0.06216538f, 0.10745242f }};
Arr<float, 128> grP;
Arr<float, 16> grLo {{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f }};
Arr<float, 16> grHi {{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }};
Arr<float, 128> adP;
Arr<float, 16> adLo {{ 0.0f, 0.0f, 0.0f, 1.0f, -1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }};
Arr<float, 16> adHi {{ 7.0f, 7.0f, 1.0f, 64.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 20.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }};
Arr<float, 128> spP;
Arr<float, 16> spLo {{ 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, -1.0f, -1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }};
Arr<float, 16> spHi {{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }};
Arr<float, 65536> spEnv;
Arr<int, 48> spKey;
Arr<float, 2048> spRe;
Arr<float, 2048> spIm;
Arr<float, 1024> spCos;
Arr<float, 1024> spSin;
Arr<float, 512> spCum;
bool         spTwOk = false;
Arr<float, 128> sfP;
Arr<float, 128> bpP;
Arr<float, 16> bpLo {{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }};
Arr<float, 16> bpHi {{ 2.0f, 8.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 4.0f, 11.0f, 1.0f, 1.0f, 1.0f }};
Arr<float, 12> bpJust {{ 0.0f, 11.7f, 3.9f, 15.6f, -13.7f, -2.0f, -9.8f, 2.0f, 13.7f, -15.6f, 17.6f, -11.7f }};
Arr<float, 12> bpHigh {{ 0.0f, 0.0f, 3.9f, 0.0f, -13.7f, -2.0f, 0.0f, 2.0f, 0.0f, -15.6f, -31.2f, 0.0f }};
Arr<float, 15> bpChord {{ 0.0f, 0.0f, 0.0f,  0.0f, 12.0f, 12.0f,  0.0f, 12.0f, 19.0f,  0.0f, 7.0f, 12.0f,  0.0f, 12.0f, 15.0f }};
Arr<float, 128> smP;
Arr<float, 524288> smBufR;
Arr<bool, 8> smSt;
Arr<float, 96> swP;
Arr<float, 16> swPan {{ 0.0f, 0.6f, -0.6f, 0.9f, -0.3f, 0.3f, -0.9f, 0.5f, -0.5f, 0.8f, -0.8f, 0.2f, -0.2f, 0.7f, -0.7f, 0.4f }};
Arr<float, 256> phyP;
Arr<float, 32> phLo {{ 0.0f, 0.0f, 2.0f, 0.0f, 0.02f, 0.0f, 0.0f, 0.0f, 0.0f, 0.02f, 0.0f, 0.0f, 0.0f, -24.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }};
Arr<float, 32> phHi {{ 1.0f, 1.0f, 3000.0f, 8.0f, 20.0f, 1.0f, 1.0f, 1.0f, 8.0f, 20.0f, 1.0f, 1.0f, 1.0f, 24.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 20.0f, 1.0f, 1.0f, 2.0f, 1.0f, 1.0f, 2.0f, 4.0f, 5.0f, 2.0f, 1.0f, 1.0f }};
Arr<float, 32> phLog {{ 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }};
Arr<float, 128> kickP;
Arr<float, 16> kqLo {{ 0.0f, 0.0f, 5.0f, 0.0f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -24.0f, 1.0f, 0.0f }};
Arr<float, 16> kqHi {{ 3.0f, 6.0f, 1000.0f, 1.0f, 3000.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 5.0f, 1.0f, 1.0f, 24.0f, 40.0f, 1.0f }};
Arr<float, 16> kqLog {{ 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f }};
float uniRandPos (int e, int j)
    {
        float s = float (sin (float (j * 7 + e * 13 + 1) * 12.9898f)) * 43758.5453f;
        return 2.0f * (s - float (floor (s))) - 1.0f;
    }
float wtWarpPhase (int mode, float amt, float ph)   
    {
        if (mode == 1)
            return float (pow (ph, 1.0f + 3.0f * amt));                    

        if (mode == 2)
            return 1.0f - float (pow (1.0f - ph, 1.0f + 3.0f * amt));      

        if (mode == 3)
        {
            float x = ph * (1.0f + 7.0f * amt);                           
            return x - float (floor (x));
        }

        if (mode == 4)
        {
            float w = 0.5f - 0.45f * amt;                                 
            if (ph < w) return ph * 0.5f / w;
            return 0.5f + (ph - w) * 0.5f / (1.0f - w);
        }

        if (mode == 5)
        {
            float x = ph * (1.0f + amt);                                  
            if (x > 1.0f) x = 2.0f - x;
            return clamp (x, 0.0f, 1.0f);
        }

        if (mode == 6)
            return ph * (1.0f - amt) + (1.0f - ph) * amt;                 

        if (mode == 9)
            return ph + amt * 0.159155f * float (sin (6.2831853f * ph));  

        if (mode == 10)
            return ph + amt * 0.05f * float (sin (31.415927f * ph));      

        if (mode == 11)
        {
            float x = ph * 4.0f;                                          
            float i = float (floor (x));
            float f = x - i;
            float s = f * f * (3.0f - 2.0f * f);
            return (i + f + (s - f) * amt) * 0.25f;
        }

        if (mode == 12)
        {
            float x = ph * (1.0f + 3.0f * amt) * 0.5f;                    
            float t = (x - float (floor (x))) * 2.0f;
            return t < 1.0f ? t : 2.0f - t;
        }

        if (mode == 18)
        {
            float x = ph * 2.0f - 1.0f;                                   
            float a = float (pow (abs (x), 1.0f + 3.0f * amt));
            return 0.5f + 0.5f * (x < 0.0f ? -a : a);
        }

        if (mode == 19)
        {
            float x = ph * 2.0f - 1.0f;                                   
            float a = float (pow (abs (x), 1.0f / (1.0f + 3.0f * amt)));
            return 0.5f + 0.5f * (x < 0.0f ? -a : a);
        }

        if (mode == 20)
            return clamp (ph / (1.0f - 0.9f * amt), 0.0f, 1.0f);           

        if (mode == 21)
        {
            float x = ph * 2.0f;                                          
            return ph + (x - float (floor (x)) - ph) * amt;
        }

        return ph;
    }
float wtWarpAmp (int mode, float amt, float y)
    {
        if (mode == 7)
        {
            float s = 2.0f + (1.0f - amt) * 254.0f;                       
            return float (floor (y * s + 0.5f)) / s;
        }

        if (mode == 8)
            return y * (1.0f - amt) + amt * float (sin (y * (1.0f + 4.0f * amt) * 1.5708f));   

        if (mode == 13)
            return clamp (y * (1.0f + 6.0f * amt), -1.0f, 1.0f);           

        if (mode == 14)
            return y + (float (abs (y)) - y) * amt;                        

        if (mode == 15)
        {
            float z = y * (1.0f + 3.0f * amt);                            
            return z - 2.0f * float (floor ((z + 1.0f) * 0.5f));
        }

        if (mode == 16)
            return y > 0.0f ? y : y * (1.0f - 0.9f * amt);                 

        if (mode == 17)
        {
            float d = 1.0f + 6.0f * amt;                                  
            return float (tanh (y * d)) / float (tanh (d));
        }

        if (mode == 22)
            return y + (4.0f * y * y * y - 3.0f * y - y) * amt;            

        if (mode == 23)
        {
            float y2 = y * y;
            return y + (y * (16.0f * y2 * y2 - 20.0f * y2 + 5.0f) - y) * amt;   
        }

        if (mode == 24)
        {
            float d = amt * 0.5f;                                         
            float a = max (float (abs (y)) - d, 0.0f) / (1.0f - d);
            return y < 0.0f ? -a : a;
        }

        if (mode == 25)
        {
            float a = float (pow (abs (y), 1.0f + 2.0f * amt));           
            return y < 0.0f ? -a : a;
        }

        if (mode == 26)
        {
            float a = float (pow (abs (y), 1.0f / (1.0f + 2.0f * amt)));  
            return y < 0.0f ? -a : a;
        }

        return y;
    }
bool wtIsAmp (int m)
    {
        return m == 7 || m == 8 || m >= 13;
    }
bool wtIsPhase (int m)
    {
        return (m >= 1 && m <= 6) || (m >= 9 && m <= 12) || (m >= 18 && m <= 21);
    }
float nextNoise()
    {
        noiseState = (noiseState * 1103515245 + 12345) & 0x7fffffff;
        return (float (noiseState) / 2147483647.0f) * 2.0f - 1.0f;
    }
int wtFrameLen (float v)
    {
        int k = clamp (int (v + 0.5f), 0, 4);
        if (k == 0) return 256;
        if (k == 1) return 512;
        if (k == 2) return 1024;
        if (k == 3) return 2048;
        return 4096;
    }
float opv (int o, int k)
    {
        return op.at (o * 64 + k);
    }
void oscRebuild (int o)
    {
        LArr<int, 16> used;
        bool    valid = true;

        for (int k = 0; k < 16; ++k)
        {
            int s = clamp (oscOrd.at (o * 16 + k), 0, 15);

            if (used.at (s) != 0)
                valid = false;

            used.at (s) = 1;
        }

        if (valid)
            for (int k = 0; k < 16; ++k)
                oscSeq.at (o * 16 + k) = clamp (oscOrd.at (o * 16 + k), 0, 15);
    }
void opSet (int o, int k, float v)
    {
        op.at (o * 64 + k) = v;


        if (k >= 13 && k <= 17)
            updateWtUni (o);

        if (k == 11 && wtLen.at (o) > 1)
            wtStartBuild (o);   
    }
void wtHalve (int n)
    {
        int m    = n >> 1;
        int mask = n - 1;

        for (int i = 0; i < m; ++i)
        {
            int   c   = i * 2;
            float acc = 0.5f * wtTmpA.at (c);

            for (int t = 0; t < 15; ++t)
            {
                int d = 2 * t + 1;
                acc += wtHalfBand.at (t) * (wtTmpA.at ((c + d) & mask) + wtTmpA.at ((c - d) & mask));
            }

            wtTmpB.at (i) = acc;
        }
    }
void wtBuildFrame (int o, int f)
    {
        int fl   = wtBFl.at (o);
        int base = o * 524288 + f * fl;

        if (fl > 2048)
        {
            for (int i = 0; i < fl; ++i)
                wtTmpA.at (i) = wtBuf.at (base + i);

            wtHalve (4096);

            for (int i = 0; i < 2048; ++i)
                wtTmpA.at (i) = wtTmpB.at (i);
        }
        else if (fl == 2048)
        {
            for (int i = 0; i < 2048; ++i)
                wtTmpA.at (i) = wtBuf.at (base + i);
        }
        else
        {
            float step = float (fl) / 2048.0f;

            for (int i = 0; i < 2048; ++i)
            {
                float x  = float (i) * step;
                int   i1 = int (x);
                float t  = x - float (i1);
                float p0 = wtBuf.at (base + (i1 + fl - 1) % fl);
                float p1 = wtBuf.at (base + i1 % fl);
                float p2 = wtBuf.at (base + (i1 + 1) % fl);
                float p3 = wtBuf.at (base + (i1 + 2) % fl);
                wtTmpA.at (i) = p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
            }
        }

        float mean = 0.0f;
        for (int i = 0; i < 2048; ++i)
            mean += wtTmpA.at (i);
        mean = mean / 2048.0f;

        int mb = (o * 256 + f) * 4096;

        for (int i = 0; i < 2048; ++i)
        {
            float v = wtTmpA.at (i) - mean;
            wtTmpA.at (i) = v;
            wtMip.at (mb + i) = v;
        }

        int n   = 2048;
        int off = 2048;

        for (int k = 1; k <= 8; ++k)
        {
            wtHalve (n);
            n = n >> 1;

            for (int i = 0; i < n; ++i)
            {
                wtTmpA.at (i) = wtTmpB.at (i);
                wtMip.at (mb + off + i) = wtTmpB.at (i);
            }

            off += n;
        }
    }
void wtStartBuild (int o)
    {
        int len = wtLen.at (o);

        if (len < 2)
        {
            wtHas.at (o) = false;
            wtBuilding.at (o) = false;
            return;
        }

        int fl = min (wtFrameLen (opv (o, 11)), len);
        wtBFl.at (o)  = fl;
        wtFr.at (o)   = clamp (len / fl, 1, 256);
        wtBNext.at (o) = 0;
        wtHas.at (o)  = false;
        wtBuilding.at (o) = true;
    }
void wtBuildTick()
    {
        wtBCtr = (wtBCtr + 1) & 31;
        if (wtBCtr != 0) return;

        for (int o = 0; o < 6; ++o)
        {
            if (wtBuilding.at (o))
            {
                int f = wtBNext.at (o);
                wtBuildFrame (o, f);
                wtBNext.at (o) = f + 1;

                if (f + 1 >= wtFr.at (o))
                {
                    wtBuilding.at (o) = false;
                    wtHas.at (o) = true;
                }

                return;
            }
        }
    }
void updateWtUni (int o)
    {
        int   n     = clamp (int (opv (o, 13) + 0.5f), 1, 16);
        float det   = clamp (opv (o, 14), 0.0f, 1.0f);
        float blend = clamp (opv (o, 15), 0.0f, 1.0f);
        float width = clamp (opv (o, 16), 0.0f, 1.0f);
        int   style = clamp (int (opv (o, 17) + 0.5f), 0, 5);

        uniCnt.at (o) = n;

        float powSum = 0.0f;
        float dtn    = jpDetCurve (det);

        for (int j = 0; j < 16; ++j)
        {
            float pos = 0.0f;
            if (n > 1)
                pos = 2.0f * float (j) / float (n - 1) - 1.0f;

            float ratio = 1.0f;
            float w     = blend + (1.0f - blend) * (1.0f - abs (pos));

            if (style <= 3)
            {
                float dpos = pos;
                if (style == 1)      dpos = pos * abs (pos);
                else if (style == 2) dpos = (pos < 0.0f ? -1.0f : 1.0f) * float (sqrt (abs (pos)));
                else if (style == 3 && n > 1) dpos = uniRandPos (o, j);

                float cents = dpos * det * 50.0f;
                ratio = float (pow (2.0f, cents / 1200.0f));
                uniCents.at (o * 16 + j) = dpos * 50.0f;
            }
            else if (style == 4)
            {
                
                float t  = (pos + 1.0f) * 3.0f;
                int   i0 = clamp (int (t), 0, 5);
                float fr = t - float (i0);
                float of = jpOff.at (i0) * (1.0f - fr) + jpOff.at (i0 + 1) * fr;
                ratio = 1.0f + of * dtn;
                uniCents.at (o * 16 + j) = 0.0f;
                float cG = -0.55366f * blend + 0.99785f;
                float sG = -0.73764f * blend * blend + 1.2841f * blend + 0.044372f;
                w = abs (pos) < 0.001f ? cG : sG;
            }
            else
            {
                
                float dp = pos * (0.55f + 0.45f * abs (pos));
                ratio = 1.0f + dp * 0.22f * float (pow (det, 1.6f));
                uniCents.at (o * 16 + j) = 0.0f;
            }

            uniRatio.at (o * 16 + j) = ratio;

            if (j >= n) w = 0.0f;
            powSum += w * w;

            float pp  = pos * width;
            float ang = (pp + 1.0f) * 0.25f * float (pi);
            uniGL.at (o * 16 + j) = w * float (cos (ang)) * 1.4142f;
            uniGR.at (o * 16 + j) = w * float (sin (ang)) * 1.4142f;
        }

        float norm = 1.0f / float (sqrt (max (powSum, 0.01f)));

        for (int j = 0; j < 16; ++j)
        {
            uniGL.at (o * 16 + j) = uniGL.at (o * 16 + j) * norm;
            uniGR.at (o * 16 + j) = uniGR.at (o * 16 + j) * norm;
        }
    }
void resetWtUni (int vi, int o)
    {
        float spread = clamp (opv (o, 29), 0.0f, 1.0f);

        for (int j = 0; j < 16; ++j)
        {
            double rp = double (clamp (opv (o, 8), 0.0f, 1.0f));
            if (opv (o, 9) > 0.5f)
                rp = double (nextNoise() * 0.5f + 0.5f);
            else if (j > 0 && spread > 0.0f)
            {
                rp = rp + double (spread * (nextNoise() * 0.5f + 0.5f));
                rp = rp - double (floor (float (rp)));
            }

            voices.at (vi).wtUPh.at (o * 16 + j) = rp;
        }
    }
int wtLevel (float f)
    {
        float q = f * 1780.0f / float (sampleRate);   
        int   k = 0;
        float t = 1.0f;

        while (t < q && k < 8)
        {
            t = t * 2.0f;
            k = k + 1;
        }

        return k;
    }
float wtMipRead (int base, int len, float x)
    {
        int   mask = len - 1;
        int   i    = int (x);
        float t    = x - float (i);
        float p0   = wtMip.at (base + ((i - 1) & mask));
        float p1   = wtMip.at (base + (i & mask));
        float p2   = wtMip.at (base + ((i + 1) & mask));
        float p3   = wtMip.at (base + ((i + 2) & mask));
        return p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
    }
float wtMipRead2 (int baseA, int baseB, int len, float x, float ff)
    {
        int   mask = len - 1;
        int   i    = int (x);
        float t    = x - float (i);
        int   i0   = (i - 1) & mask;
        int   i1   = i & mask;
        int   i2   = (i + 1) & mask;
        int   i3   = (i + 2) & mask;
        float a0   = wtMip.at (baseA + i0);
        float a1   = wtMip.at (baseA + i1);
        float a2   = wtMip.at (baseA + i2);
        float a3   = wtMip.at (baseA + i3);
        float p0   = a0 + (wtMip.at (baseB + i0) - a0) * ff;
        float p1   = a1 + (wtMip.at (baseB + i1) - a1) * ff;
        float p2   = a2 + (wtMip.at (baseB + i2) - a2) * ff;
        float p3   = a3 + (wtMip.at (baseB + i3) - a3) * ff;
        return p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
    }
float wtMipReadLin (int base, int len, float x)
    {
        int   mask = len - 1;
        int   i    = int (x);
        float t    = x - float (i);
        float p1   = wtMip.at (base + (i & mask));
        float p2   = wtMip.at (base + ((i + 1) & mask));
        return p1 + t * (p2 - p1);
    }
float wtReadEco (int o, int lvl, double phase, int fa, int fb, float ff)
    {
        int   len = 2048 >> lvl;
        int   off = 4096 - (4096 >> lvl);
        float x   = float (phase) * float (len);
        float va  = wtMipReadLin ((o * 256 + fa) * 4096 + off, len, x);

        if (fb == fa || ff <= 0.0f)
            return va;

        float vb = wtMipReadLin ((o * 256 + fb) * 4096 + off, len, x);
        return va + (vb - va) * ff;
    }
float wtRead (int o, int lvl, double phase, int fa, int fb, float ff, int fmode, int fm, int fc)
    {
        int   len = 2048 >> lvl;
        int   off = 4096 - (4096 >> lvl);
        float x   = float (phase) * float (len);
        float va  = wtMipRead ((o * 256 + fa) * 4096 + off, len, x);

        if (fb == fa || ff <= 0.0f)
            return va;

        float vb = wtMipRead ((o * 256 + fb) * 4096 + off, len, x);

        if (fmode == 1)
        {
            float p0 = wtMipRead ((o * 256 + fm) * 4096 + off, len, x);
            float p3 = wtMipRead ((o * 256 + fc) * 4096 + off, len, x);
            return va + 0.5f * ff * (vb - p0 + ff * (2.0f * p0 - 5.0f * va + 4.0f * vb - p3 + ff * (3.0f * (va - vb) + p3 - p0)));
        }

        return va + (vb - va) * ff;
    }
F2 wtStep (int o, int vi, float freq, float pos, int fl, float pm, float a1m, float a2m, float a3m)
    {
        float sr  = float (sampleRate);
        int   n   = uniCnt.at (o);
        int   m1  = clamp (int (opv (o, 18) + 0.5f), 0, 26);
        int   m2  = clamp (int (opv (o, 20) + 0.5f), 0, 26);
        int   m3  = clamp (int (wtP.at (o * 16) + 0.5f), 0, 26);
        float a1  = clamp (opv (o, 19) + a1m * 0.5f, 0.0f, 1.0f);
        float a2  = clamp (opv (o, 21) + a2m * 0.5f, 0.0f, 1.0f);
        float a3  = clamp (wtP.at (o * 16 + 1) + a3m * 0.5f, 0.0f, 1.0f);
        int   fmode = clamp (int (wtP.at (o * 16 + 2) + 0.5f), 0, 2);
        int   lvBias = int ((1.0f - clamp (wtP.at (o * 16 + 3), 0.0f, 1.0f)) * 6.0f + 0.5f);
        float sL  = 0.0f;
        float sR  = 0.0f;

        int   nFr = max (wtFr.at (o), 1);
        float fp  = clamp (pos, 0.0f, 1.0f) * float (nFr - 1);
        int   fa  = clamp (int (fp), 0, nFr - 1);
        int   fb  = min (fa + 1, nFr - 1);
        float ff  = fp - float (fa);

        if (fmode == 2)
        {
            fa = clamp (int (fp + 0.5f), 0, nFr - 1);
            fb = fa;
            ff = 0.0f;
        }

        int fm = max (fa - 1, 0);
        int fc = min (fb + 1, nFr - 1);

        
        
        int lvlAll = -1;

        if (n > 2 && opv (o, 17) < 3.5f)
        {
            int lvLo = wtLevel (clamp (freq * 0.9640f, 1.0f, sr * 0.45f));
            int lvHi = wtLevel (clamp (freq * 1.0380f, 1.0f, sr * 0.45f));
            if (lvLo == lvHi)
                lvlAll = lvLo;
        }

        
        float alv = wtAlias.at (o);
        bool  eco = alv > 1.5f;

        if (alv > 0.5f && ! eco)
            lvlAll = 0;

        float udr = clamp (opv (o, 28), 0.0f, 1.0f) * 0.007f;

        
        int fastN = 0;
        bool two  = ! (fb == fa || ff <= 0.0f);

        if (lvlAll >= 0 && pm == 0.0f && m1 == 0 && m2 == 0 && m3 == 0 && udr <= 0.0f && (eco || fmode != 1 || ! two))
        {
            int     lvF   = lvlAll;
            if (lvBias > 0) lvF = min (lvF + lvBias, 8);
            int     len   = 2048 >> lvF;
            int     off   = 4096 - (4096 >> lvF);
            float   flen  = float (len);
            int     baseA = (o * 256 + fa) * 4096 + off;
            int     baseB = (o * 256 + fb) * 4096 + off;
            float   fmax  = sr * 0.45f;
            double per   = period;
            bool    inRange = freq * 0.970f >= 1.0f && freq * 1.030f <= fmax;

            for (int j = 0; j < n; ++j)
            {
                int     si = o * 16 + j;
                double ph = voices.at (vi).wtUPh.at (si);
                float   f  = freq * uniRatio.at (si);
                if (! inRange) f = clamp (f, 1.0f, fmax);   
                float   x  = min (float (ph), 0.99999f) * flen;   
                float   y;

                if (eco)
                {
                    y = wtMipReadLin (baseA, len, x);
                    if (two) y = y + (wtMipReadLin (baseB, len, x) - y) * ff;
                }
                else
                {
                    y = two ? wtMipRead2 (baseA, baseB, len, x, ff) : wtMipRead (baseA, len, x);   
                }

                sL += y * uniGL.at (si);
                sR += y * uniGR.at (si);

                ph += double (f) * per;
                if (ph >= 1.0) ph -= 1.0;
                voices.at (vi).wtUPh.at (si) = ph;
            }

            fastN = n;
        }
        

        for (int j = fastN; j < n; ++j)
        {
            int     si = o * 16 + j;
            double ph = voices.at (vi).wtUPh.at (si);
            float   f  = clamp (freq * uniRatio.at (si) * (1.0f + udr * uniDriftRaw (vi, o, j, udr > 0.0f)), 1.0f, sr * 0.45f);

            float rp = float (ph);
            if (pm != 0.0f)
            {
                rp = rp + pm;
                rp = rp - float (floor (rp));
            }
            if (wtIsPhase (m1)) rp = wtWarpPhase (m1, a1, rp);
            if (wtIsPhase (m2)) rp = wtWarpPhase (m2, a2, rp);
            if (wtIsPhase (m3)) rp = wtWarpPhase (m3, a3, rp);
            double rph = double (clamp (rp, 0.0f, 0.99999f));

            int lv = lvlAll >= 0 ? lvlAll : wtLevel (f);
            if (lvBias > 0) lv = min (lv + lvBias, 8);
            float y = eco ? wtReadEco (o, lv, rph, fa, fb, ff) : wtRead (o, lv, rph, fa, fb, ff, fmode, fm, fc);

            if (wtIsAmp (m1)) y = wtWarpAmp (m1, a1, y);
            if (wtIsAmp (m2)) y = wtWarpAmp (m2, a2, y);
            if (wtIsAmp (m3)) y = wtWarpAmp (m3, a3, y);

            sL += y * uniGL.at (si);
            sR += y * uniGR.at (si);

            ph += double (f) * period;
            if (ph >= 1.0) ph -= 1.0;
            voices.at (vi).wtUPh.at (si) = ph;
        }

        
        int zi = o * 4;

        if (m1 != 0 || m2 != 0 || m3 != 0)
        {
            float yl = sL - voices.at (vi).wtDcS.at (zi)     + 0.9995f * voices.at (vi).wtDcS.at (zi + 1);
            float yr = sR - voices.at (vi).wtDcS.at (zi + 2) + 0.9995f * voices.at (vi).wtDcS.at (zi + 3);
            voices.at (vi).wtDcS.at (zi)     = sL;
            voices.at (vi).wtDcS.at (zi + 1) = yl;
            voices.at (vi).wtDcS.at (zi + 2) = sR;
            voices.at (vi).wtDcS.at (zi + 3) = yr;
            sL = yl;
            sR = yr;
        }
        else
        {
            voices.at (vi).wtDcS.at (zi)     = 0.0f;
            voices.at (vi).wtDcS.at (zi + 1) = 0.0f;
            voices.at (vi).wtDcS.at (zi + 2) = 0.0f;
            voices.at (vi).wtDcS.at (zi + 3) = 0.0f;
        }

        return F2 (sL, sR);
    }
float smpRead (int o, double pos)
    {
        int   i0 = int (pos);
        float fr = float (pos - double (i0));
        int   i1 = i0 + 1;
        int   len  = smpLen.at (o);
        if (i1 >= len) i1 = i0;
        return smMono (o, i0) * (1.0f - fr) + smMono (o, i1) * fr;
    }
void terSet (int o, int j, float v)
    {
        terP.at (o * 16 + j) = v;
    }
float terq (int o, int j)
    {
        float v = terP.at (o * 16 + j);
        float m = vmod.at (540 + 16 * o + j);

        if (m != 0.0f)
        {
            if (trLog.at (j) > 0.5f)
                v *= float (pow (2.0f, m * 3.0f));
            else
                v += m * 0.5f * (trHi.at (j) - trLo.at (j));

            v = clamp (v, trLo.at (j), trHi.at (j));
        }

        return v;
    }
void terNoteOn (int vi, int o)
    {
        for (int i = 0; i < 6; ++i)
            voices.at (vi).phs.at (2000 + 6 * o + i) = 0.0f;
    }
float terFn (int t, float x, float y, float s)
    {
        float u  = x * s;
        float v  = y * s;
        float tp = 6.2831853f;
        float z  = 0.0f;

        if (t == 0)
            z = float (sin (tp * u) * sin (tp * v));
        else if (t == 1)
            z = float (sin (tp * 1.5f * s * sqrt (x * x + y * y)));
        else if (t == 2)
            z = u * u - v * v;
        else if (t == 3)
        {
            float cu = clamp (u, -1.0f, 1.0f);
            float cv = clamp (v, -1.0f, 1.0f);
            z = (4.0f * cu * cu * cu - 3.0f * cu) * (2.0f * cv * cv - 1.0f);
        }
        else if (t == 4)
            z = float (tanh (4.0f * sin (tp * u) * sin (tp * v)));
        else if (t == 5)
            z = float (sin (3.0f * atan2 (y, x) + tp * 1.5f * s * sqrt (x * x + y * y)));
        else if (t == 6)
            z = float (sin (tp * 1.5f * s * (abs (x) + abs (y))));
        else if (t == 7)
            z = float (sin (tp * u) + sin (tp * 1.37f * v) + sin (tp * 0.71f * (u + v))) * 0.3333f;
        else if (t == 8)
            z = float (cos (tp * u) + cos (tp * v)) * 0.5f;
        else if (t == 9)
        {
            float g0 = float (exp (-((u - 0.5f) * (u - 0.5f) + (v - 0.5f) * (v - 0.5f)) * 6.0f));
            float g1 = float (exp (-((u + 0.5f) * (u + 0.5f) + (v - 0.5f) * (v - 0.5f)) * 6.0f));
            float g2 = float (exp (-((u + 0.5f) * (u + 0.5f) + (v + 0.5f) * (v + 0.5f)) * 6.0f));
            float g3 = float (exp (-((u - 0.5f) * (u - 0.5f) + (v + 0.5f) * (v + 0.5f)) * 6.0f));
            z = (g0 - g1 + g2 - g3) * 1.6f;
        }
        else if (t == 10)
        {
            float a = 1.0f;

            for (int k = 0; k < 4; ++k)
            {
                z += float (sin (tp * a * u + float (k) * 1.7f) * sin (tp * a * v + float (k) * 0.9f)) / a;
                a *= 2.0f;
            }

            z *= 0.5333f;
        }
        else if (t == 11)
            z = float (sin (tp * u + 3.0f * sin (tp * v)));
        
        else if (t == 12)
        {   
            float r = sqrt ((x - 0.35f) * (x - 0.35f) + (y + 0.2f) * (y + 0.2f)); z = sin (tp * 4.0f * s * r) * exp (-1.0f * r) * 1.5f;
        }
        else if (t == 13)
        {   
            float q = (u + v) * 0.5f + 0.5f; z = (q - floor (q)) * 2.0f - 1.0f;
        }
        else if (t == 14)
        {   
            float q1 = u * 0.5f + 0.25f; float q2 = v * 0.5f + 0.25f; z = (abs (2.0f * (q1 - floor (q1)) - 1.0f) + abs (2.0f * (q2 - floor (q2)) - 1.0f)) * 1.0f - 1.0f;
        }
        else if (t == 15)
        {   
            z = sin (tp * 1.5f * u * v);
        }
        else if (t == 16)
        {   
            float r = sqrt (x * x + y * y); z = cos (5.0f * atan2 (y, x)) * (1.0f - 0.5f * r) * sin (tp * 0.5f * s * r + 1.5708f);
        }
        else if (t == 17)
        {   
            float r = sqrt (x * x + y * y); z = sin (2.0f * atan2 (y, x) - tp * 1.5f * s * r) * (1.0f - 0.4f * r);
        }
        else if (t == 18)
        {   
            float d1 = sqrt ((x - 0.3f) * (x - 0.3f) + y * y); float d2 = sqrt ((x + 0.3f) * (x + 0.3f) + y * y); z = sin (tp * 4.0f * s * d1) * sin (tp * 4.0f * s * d2);
        }
        else if (t == 19)
        {   
            z = (sin (tp * u) + sin (tp * v) + sin (tp * (u + v)) + sin (tp * sqrt (u * u + v * v))) * 0.25f;
        }
        else if (t == 20)
        {   
            z = tanh (2.5f * (sin (tp * u) + sin (tp * v)));
        }
        else if (t == 21)
        {   
            z = 1.0f - 2.0f * abs (sin (tp * 0.75f * u + 1.5f * sin (tp * 0.5f * v)));
        }
        else if (t == 22)
        {   
            z = sin (tp * 1.5f * u / (0.5f + abs (v)));
        }
        else if (t == 23)
        {   
            float q = sin (tp * u) * 0.5f + sin (tp * v) * 0.5f; z = floor (q * 3.0f + 0.5f) / 3.0f;
        }
        else if (t == 24)
        {   
            z = sin (tp * ((u - 0.3f) * (u - 0.3f) + (v + 0.2f) * (v + 0.2f)) * 3.0f);
        }
        else if (t == 25)
        {   
            z = 0.5f * (sin (tp * 4.0f * u + sin (tp * v)) + sin (tp * 4.3f * u));
        }
        else if (t == 26)
        {   
            z = sin (tp * (u + 0.5f * sin (tp * v))) * sin (tp * (v + 0.5f * sin (tp * u)));
        }
        else if (t == 27)
        {   
            z = clamp (8.0f * sin (tp * 0.5f * u) * sin (tp * 0.5f * v), -1.0f, 1.0f);
        }
        else if (t == 28)
        {   
            z = sin (tp * (abs (u) + abs (v))) * cos (tp * (abs (u) - abs (v)));
        }
        else if (t == 29)
        {   
            z = sin (5.0f * sin (tp * u + 1.0f) + 5.0f * sin (tp * v + 2.0f));
        }
        else if (t == 30)
        {   
            z = (sin (tp * u) + 0.5f * sin (2.0f * tp * u) + 0.33f * sin (3.0f * tp * u)) * cos (tp * 0.5f * v) * 0.7f;
        }
        else if (t == 31)
        {   
            float r = sqrt (x * x + y * y); z = sin (4.0f * (atan2 (y, x) + 2.0f * s * r));
        }
        else if (t == 32)
        {   
            float q = max (abs (u), abs (v)); z = sin (tp * 1.5f * q);
        }
        else if (t == 33)
        {   
            z = 2.0f * exp (-3.0f * (u * u + v * v)) * sin (tp * 3.0f * u + tp * 2.0f * v);
        }
        else if (t == 34)
        {   
            float q1 = v * 1.0f + 0.25f; float q2 = u * 0.5f + 0.5f * (abs (2.0f * (q1 - floor (q1)) - 1.0f)) + 0.25f; z = abs (2.0f * (q2 - floor (q2)) - 1.0f) * 2.0f - 1.0f;
        }
        else
        {   
            z = (sin (tp * 2.0f * u) * cos (tp * 3.0f * v) + 0.5f * sin (tp * 5.0f * (u + v))) * 0.66f;
        }
        

        return clamp (z, -1.0f, 1.0f);
    }
float terStep (int vi, int o, float f0, float pm, int tA, float scale, float warp, float fold)
    {
        int   sb = 2000 + 6 * o;
        float dt = float (period);
        float ph = voices.at (vi).phs.at (sb);
        float tp = 6.2831853f;

        float rp = ph + pm;
        rp = rp - float (floor (rp));
        float a  = tp * rp;

        float shp = terq (o, 7);
        float cs  = float (cos (a));
        float sn  = float (sin (terq (o, 5) * a + tp * terq (o, 6)));

        if (shp > 0.001f)
        {
            float ex = 1.0f - 0.75f * shp;
            cs = cs < 0.0f ? -float (pow (-cs, ex)) : float (pow (cs, ex));
            sn = sn < 0.0f ? -float (pow (-sn, ex)) : float (pow (sn, ex));
        }

        float velK = 1.0f + terq (o, 15) * (clamp (voices.at (vi).velRaw, 0.0f, 1.0f) - 0.5f) * 2.0f;
        float dx   = clamp (terq (o, 2) * velK, 0.0f, 1.0f) * cs;
        float dy   = clamp (terq (o, 3) * velK, 0.0f, 1.0f) * sn;
        float th   = tp * terq (o, 4);
        float x    = terq (o, 0) + dx * float (cos (th)) - dy * float (sin (th));
        float y    = terq (o, 1) + dx * float (sin (th)) + dy * float (cos (th));

        float md = terq (o, 9);

        if (md > 0.0005f)
        {
            float mp = voices.at (vi).phs.at (sb + 4) + terq (o, 8) * dt;
            mp = mp - float (floor (mp));
            voices.at (vi).phs.at (sb + 4) = mp;
            x += md * 0.5f * float (sin (tp * mp));
            y += md * 0.5f * float (cos (tp * 1.3f * mp));
        }

        x = clamp (x, -1.0f, 1.0f);
        y = clamp (y, -1.0f, 1.0f);

        if (warp > 0.001f)
        {
            float x2 = x + warp * 0.5f * float (sin (tp * (y + 0.13f)));
            float y2 = y + warp * 0.5f * float (sin (tp * (1.3f * x + 0.4f)));
            x = clamp (x2, -1.0f, 1.0f);
            y = clamp (y2, -1.0f, 1.0f);
        }

        float s     = 0.25f * float (pow (16.0f, scale));
        float morph = terq (o, 11);
        float z;

        if (morph < 0.001f)
            z = terFn (tA, x, y, s);
        else if (morph > 0.999f)
            z = terFn (clamp (int (terq (o, 10) + 0.5f), 0, 35), x, y, s);
        else
            z = terFn (tA, x, y, s) * (1.0f - morph) + terFn (clamp (int (terq (o, 10) + 0.5f), 0, 35), x, y, s) * morph;

        if (fold > 0.001f)
            z = z * (1.0f - fold) + fold * float (sin (z * (1.0f + 4.0f * fold) * 1.5708f));

        float dr = terq (o, 13);

        if (dr > 0.001f)
        {
            float g = 1.0f + dr * 6.0f;
            z = float (tanh (z * g)) / float (tanh (g));
        }

        float bits = terq (o, 14);

        if (bits < 15.95f)
        {
            float q = float (pow (2.0f, bits - 1.0f));
            z = floor (z * q + 0.5f) / q;
        }

        
        float sm = terq (o, 12);
        float om = 1.0f - sm;
        float lg = clamp (1.0f - float (exp (-tp * f0 * (3.0f + 200.0f * om * om * om))), 0.0f, 1.0f);
        float lp = voices.at (vi).phs.at (sb + 1);
        lp += lg * (z - lp);
        voices.at (vi).phs.at (sb + 1) = lp;

        float x1 = voices.at (vi).phs.at (sb + 2);
        float y1 = voices.at (vi).phs.at (sb + 3);
        float yo = lp - x1 + 0.995f * y1;
        voices.at (vi).phs.at (sb + 2) = lp;
        voices.at (vi).phs.at (sb + 3) = yo;

        ph += f0;
        ph = ph - float (floor (ph));
        voices.at (vi).phs.at (sb) = ph;

        return yo * 0.8f;
    }
float wgLpDelay (float a, float w)
    {
        return float (atan2 (a * float (sin (w)), 1.0f - a * float (cos (w)))) / w;
    }
float wgLpGain (float a, float w)
    {
        return (1.0f - a) / float (sqrt (1.0f - 2.0f * a * float (cos (w)) + a * a));
    }
void jpSet (int o, int j, float v)
    {
        jpP.at (o * 16 + j) = v;
    }
float jpq (int o, int j)
    {
        float v = jpP.at (o * 16 + j);
        float m = vmod.at (732 + 16 * o + j);

        if (m != 0.0f)
        {
            v += m * 0.5f * (jpHi.at (j) - jpLo.at (j));
            v = clamp (v, jpLo.at (j), jpHi.at (j));
        }

        return v;
    }
float jpGet (int vi, int i)
    {
        return voices.at (vi).jps.at (i);
    }
void jpPut (int vi, int i, float v)
    {
        voices.at (vi).jps.at (i) = v;
    }
float jpDetCurve (float xf)
    {
        double x = double (clamp (xf, 0.0f, 1.0f));
        double y = 10028.7312891634;
        y = y * x - 50818.8652045924;
        y = y * x + 111363.4808729368;
        y = y * x - 138150.6761080548;
        y = y * x + 106649.6679158292;
        y = y * x - 53046.9642751875;
        y = y * x + 17019.9518580080;
        y = y * x - 3425.0836591318;
        y = y * x + 404.2703938388;
        y = y * x - 24.1878824391;
        y = y * x + 0.6717417634;
        y = y * x + 0.0030115596;
        return clamp (float (y), 0.0f, 1.0f);
    }
void jpNoteOn (int vi, int o)
    {
        if (int (op.at (o * 64) + 0.5f) != 7)
            return;

        for (int i = 0; i < 64; ++i)
            voices.at (vi).jps.at (o * 64 + i) = 0.0f;

        for (int k = 0; k < 7; ++k)
            voices.at (vi).jps.at (o * 64 + k) = nextNoise() * 0.5f + 0.5f;
    }
void jpWeights (int vi, int o)
    {
        int   sb = o * 64;
        float ex = 0.3f + 2.2f * jpq (o, 11);
        float pk = 2.0f + 20.0f * jpq (o, 12);
        float ss = 0.0f;

        for (int n = 1; n <= 32; ++n)
        {
            float d = (float (n) - pk) / (1.0f + 0.15f * pk);
            float a = float (pow (float (n), -ex)) * (1.0f + 3.0f * float (exp (-0.5f * d * d)));
            jpPut (vi, sb + 31 + n, a);
            ss += a * a;
        }

        float g = 0.5f / sqrt (ss * 0.5f + 0.000001f);

        for (int n = 1; n <= 32; ++n)
            jpPut (vi, sb + 31 + n, jpGet (vi, sb + 31 + n) * g);
    }
float jpTri (float q)
    {
        return q < 0.5f ? 4.0f * q - 1.0f : 3.0f - 4.0f * q;
    }
F2 jpStep (int vi, int o, float freq, float pm)
    {
        float sr = float (sampleRate);
        int   sb = o * 64;
        int   wv = clamp (int (jpq (o, 0) + 0.5f), 0, 8);
        float dt = freq / sr;
        float tp = 6.2831853f;

        
        float lp = jpGet (vi, sb + 8) + jpq (o, 3) / sr;
        if (lp >= 1.0f) lp -= 1.0f;
        jpPut (vi, sb + 8, lp);
        float lfo = float (sin (tp * lp));

        float ph = jpGet (vi, sb + 7);
        float rp = ph + pm;
        rp = rp - float (floor (rp));

        float yL = 0.0f;
        float yR = 0.0f;

        if (wv == 0)
        {
            yL = 0.9f * junoRamp (rp, dt);
            yR = yL;
        }
        else if (wv == 1)
        {
            float w = clamp (jpq (o, 1) + jpq (o, 2) * 0.45f * lfo, 0.05f, 0.95f);
            yL = 0.8f * junoPulse (rp, w, dt);
            yR = yL;
        }
        else if (wv == 2)
        {
            yL = 0.9f * jpTri (rp);
            yR = yL;
        }
        else if (wv == 3)
        {
            yL = 0.9f * float (sin (tp * rp));
            yR = yL;
        }
        else if (wv == 4)
        {
            yL = 0.7f * nextNoise();
            yR = yL;
        }
        else if (wv == 5)
        {
            int cnt = int (jpGet (vi, sb + 16));

            if (cnt <= 0)
            {
                jpWeights (vi, o);
                cnt = 32;
            }

            jpPut (vi, sb + 16, float (cnt - 1));

            int   nh   = clamp (int (0.45f * sr / freq), 1, 32);
            float th   = tp * rp;
            float c2   = 2.0f * float (cos (th));
            float s1   = float (sin (th));
            float s0   = 0.0f;
            float sum  = 0.0f;

            for (int n = 1; n <= nh; ++n)
            {
                sum += jpGet (vi, sb + 31 + n) * s1;
                float sn = c2 * s1 - s0;
                s0 = s1;
                s1 = sn;
            }

            yL = sum;
            yR = yL;
        }
        else if (wv == 6)
        {
            float dtn = jpDetCurve (jpq (o, 4));
            float mx  = jpq (o, 5);
            float cG  = -0.55366f * mx + 0.99785f;
            float sG  = -0.73764f * mx * mx + 1.2841f * mx + 0.044372f;
            float c   = 0.0f;
            float sl  = 0.0f;
            float sr2 = 0.0f;

            for (int k = 0; k < 7; ++k)
            {
                float f  = freq * (1.0f + jpOff.at (k) * dtn);
                float dk = f / sr;
                float p  = jpGet (vi, sb + k) + dk;
                if (p >= 1.0f) p -= 1.0f;
                jpPut (vi, sb + k, p);
                float q = p + pm;
                q = q - float (floor (q));
                float s = junoRamp (q, dk);

                if (k < 3)       sl += s;
                else if (k == 3) c = s;
                else             sr2 += s;
            }

            float wd  = jpq (o, 6);
            float mid = 0.5f * (sl + sr2);
            float xl  = 0.3f * (cG * c + sG * (mid + wd * (sl - mid)));
            float xr  = 0.3f * (cG * c + sG * (mid + wd * (sr2 - mid)));

            
            float a  = 1.0f - float (exp (-tp * freq * 0.5f / sr));
            float lL = jpGet (vi, sb + 11);
            float lR = jpGet (vi, sb + 12);
            lL += a * (xl - lL);
            lR += a * (xr - lR);
            jpPut (vi, sb + 11, lL);
            jpPut (vi, sb + 12, lR);
            yL = xl - lL;
            yR = xr - lR;
        }
        else if (wv == 7)
        {
            float k  = jpq (o, 7) * 4.5f;
            float y1 = jpGet (vi, sb + 9);
            float y2 = jpGet (vi, sb + 10);
            float x  = tp * rp + k * 0.5f * (y1 + y2) + jpq (o, 8) * 1.5f * float (sin (2.0f * tp * rp));
            float y  = float (sin (x));
            jpPut (vi, sb + 10, y1);
            jpPut (vi, sb + 9, y);
            yL = 0.9f * y;
            yR = yL;
        }
        else
        {
            float r  = 1.0f + float (floor (jpq (o, 10) * 7.0f + 0.5f));
            float q  = rp + jpq (o, 9) * 0.35f * float (sin (tp * r * rp));
            q = q - float (floor (q));
            yL = 0.9f * jpTri (q);
            yR = yL;
        }

        
        float nzm = jpq (o, 13);
        float sbm = jpq (o, 15);

        if (wv != 4 && nzm > 0.0005f)
        {
            float ln = jpGet (vi, sb + 14);
            ln += 0.6f * (nextNoise() - ln);
            jpPut (vi, sb + 14, ln);
            yL += nzm * 0.7f * ln;
            yR += nzm * 0.7f * ln;
        }

        float sp = jpGet (vi, sb + 13) + 0.5f * dt;
        if (sp >= 1.0f) sp -= 1.0f;
        jpPut (vi, sb + 13, sp);

        if (sbm > 0.0005f)
        {
            float sub = 0.6f * sbm * junoPulse (sp, 0.5f, 0.5f * dt);
            yL += sub;
            yR += sub;
        }

        float dr = jpq (o, 14);

        if (dr > 0.001f)
        {
            float gd = 1.0f + dr * 6.0f;
            float nrm = 1.0f / float (tanh (gd));
            yL = float (tanh (yL * gd)) * nrm;
            yR = float (tanh (yR * gd)) * nrm;
        }

        ph += dt;
        if (ph >= 1.0f) ph -= 1.0f;
        jpPut (vi, sb + 7, ph);

        return F2 (clamp (yL, -2.0f, 2.0f), clamp (yR, -2.0f, 2.0f));
    }
void grSet (int o, int j, float v)
    {
        grP.at (o * 16 + j) = v;
    }
float grq (int o, int j)
    {
        float v = grP.at (o * 16 + j);
        float m = vmod.at (828 + 16 * o + j);

        if (m != 0.0f)
        {
            v += m * 0.5f * (grHi.at (j) - grLo.at (j));
            v = clamp (v, grLo.at (j), grHi.at (j));
        }

        return v;
    }
void grNoteOn (int vi, int o)
    {
        if (int (op.at (o * 64) + 0.5f) != 8)
            return;

        for (int i = 0; i < 96; ++i)
            voices.at (vi).grs.at (o * 96 + i) = 0.0f;
    }
F2 grStep (int vi, int o, float cf, float st)
    {
        int   len = smpLen.at (o);

        if (! smpHas.at (o) || len < 2)
            return F2 (0.0f, 0.0f);

        float sr = float (sampleRate);
        int   sb = o * 96;
        float fl = float (len);

        
        float scan = grq (o, 8);
        float acc  = voices.at (vi).grs.at (sb + 73);

        if (scan != 0.0f)
        {
            acc += scan / fl;
            acc = acc - float (floor (acc));
            voices.at (vi).grs.at (sb + 73) = acc;
        }

        float timer = voices.at (vi).grs.at (sb + 72) - 1.0f;

        if (timer <= 0.0f)
        {
            float dens  = float (pow (200.0f, grq (o, 2)));
            float glenF = max (5.0f * float (pow (100.0f, grq (o, 1))) * 0.001f * sr, 16.0f);
            int   g     = -1;

            for (int k = 0; k < 12; ++k)
            {
                if (voices.at (vi).grs.at (sb + k * 6) <= 0.0f)
                {
                    g = k;
                    break;
                }
            }

            if (g >= 0)
            {
                float vel   = clamp (voices.at (vi).velRaw, 0.0f, 1.0f);
                float pos   = grq (o, 0) + grq (o, 11) * vel + acc + grq (o, 3) * 0.5f * nextNoise();
                pos = pos - float (floor (pos));
                float semi  = grq (o, 4) * 12.0f * nextNoise();
                float rate  = clamp (cf / max (float (noteHz (int (opv (o, 12) + 0.5f))), 1.0f) * float (pow (2.0f, st + semi / 12.0f)), 0.02f, 16.0f);

                if (nextNoise() * 0.5f + 0.5f < grq (o, 7))
                    rate = -rate;

                float pn    = grq (o, 5) * nextNoise();
                float ang   = (pn + 1.0f) * 0.78539816f;
                float norm  = 1.0f / sqrt (max (1.0f, glenF / sr * dens));
                int   gb    = sb + g * 6;
                voices.at (vi).grs.at (gb)     = glenF;
                voices.at (vi).grs.at (gb + 1) = 0.0f;
                voices.at (vi).grs.at (gb + 2) = pos * fl;
                voices.at (vi).grs.at (gb + 3) = rate;
                voices.at (vi).grs.at (gb + 4) = float (cos (ang)) * norm;
                voices.at (vi).grs.at (gb + 5) = float (sin (ang)) * norm;
            }

            timer = max (sr / dens * (1.0f + grq (o, 9) * 0.9f * nextNoise()), 1.0f);
        }

        voices.at (vi).grs.at (sb + 72) = timer;

        float sh = grq (o, 6);
        float yL = 0.0f;
        float yR = 0.0f;

        for (int k = 0; k < 12; ++k)
        {
            int   gb = sb + k * 6;
            float gl = voices.at (vi).grs.at (gb);

            if (gl > 0.0f)
            {
                float age = voices.at (vi).grs.at (gb + 1);
                float u   = age / gl;
                float hn  = 0.5f - 0.5f * float (cos (6.2831853f * u));
                float tr  = clamp (8.0f * min (u, 1.0f - u), 0.0f, 1.0f);
                float w   = hn * (1.0f - sh) + tr * sh;
                float p   = voices.at (vi).grs.at (gb + 2) + voices.at (vi).grs.at (gb + 3) * age;
                p = p - fl * float (floor (p / fl));
                float s   = smpRead (o, double (p)) * w;
                yL += s * voices.at (vi).grs.at (gb + 4);
                yR += s * voices.at (vi).grs.at (gb + 5);
                age += 1.0f;
                voices.at (vi).grs.at (gb + 1) = age;

                if (age >= gl)
                    voices.at (vi).grs.at (gb) = 0.0f;
            }
        }

        float dr = grq (o, 10);

        if (dr > 0.001f)
        {
            float gd  = 1.0f + dr * 6.0f;
            float nrm = 1.0f / float (tanh (gd));
            yL = float (tanh (yL * gd)) * nrm;
            yR = float (tanh (yR * gd)) * nrm;
        }

        return F2 (clamp (yL, -2.0f, 2.0f), clamp (yR, -2.0f, 2.0f));
    }
void adSet (int o, int j, float v)
    {
        adP.at (o * 16 + j) = v;
    }
float adq (int o, int j)
    {
        float v = adP.at (o * 16 + j);
        float m = vmod.at (924 + 16 * o + j);

        if (m != 0.0f)
        {
            v += m * 0.5f * (adHi.at (j) - adLo.at (j));
            v = clamp (v, adLo.at (j), adHi.at (j));
        }

        return v;
    }
void adNoteOn (int vi, int o)
    {
        if (int (op.at (o * 64) + 0.5f) != 9)
            return;

        for (int i = 0; i < 512; ++i)
            voices.at (vi).ads.at (o * 512 + i) = 0.0f;

        for (int n = 0; n < 64; ++n)
            voices.at (vi).ads.at (o * 512 + 64 + n) = 1.0f;
    }
float adShape (int sh, int n, float f0)
    {
        float fn = float (n);
        int   od = n - (n / 2) * 2;

        if (sh == 0)
            return 1.0f / fn;

        if (sh == 1)
            return od == 1 ? 1.0f / fn : 0.0f;

        if (sh == 2)
            return od == 1 ? 1.0f / (fn * fn) * 1.6f : 0.0f;

        if (sh == 3)
        {
            if (n == 1) return 1.0f;
            if (n == 2) return 0.8f;
            if (n == 3) return 0.7f;
            if (n == 4) return 0.6f;
            if (n == 6) return 0.5f;
            if (n == 8) return 0.4f;
            return 0.0f;
        }

        if (sh == 4)
        {
            float sn = float (sin (fn * 2.3f));
            return float (pow (fn, -0.8f)) * (0.15f + sn * sn);
        }

        if (sh == 5)
        {
            float f = fn * f0;
            float a = float (exp (-0.5f * (f - 650.0f) * (f - 650.0f) / (150.0f * 150.0f))) + 0.7f * float (exp (-0.5f * (f - 1100.0f) * (f - 1100.0f) / (200.0f * 200.0f)))
                      + 0.4f * float (exp (-0.5f * (f - 2600.0f) * (f - 2600.0f) / (300.0f * 300.0f)));
            return (0.04f + a) / sqrt (fn);
        }

        if (sh == 6)
            return float (pow (fn, -0.5f)) * (1.0f - float (exp (-0.6f * fn)));

        return (n - (n / 3) * 3) == 0 ? 0.0f : 1.0f / fn;
    }
void adUpdate (int vi, int o, float f0, float sr)
    {
        int   sb  = o * 512;
        int   cnt = clamp (int (adq (o, 3) + 0.5f), 1, 64);
        int   shA = clamp (int (adq (o, 0) + 0.5f), 0, 7);
        int   shB = clamp (int (adq (o, 1) + 0.5f), 0, 7);
        float mo  = adq (o, 2);
        float vel = clamp (voices.at (vi).velRaw, 0.0f, 1.0f);
        float ex  = adq (o, 4) * 1.5f - (vel * 2.0f - 1.0f) * adq (o, 14) * 0.8f;
        float odd = adq (o, 5);
        float inh = adq (o, 6) * adq (o, 6) * 0.02f;
        float fc  = adq (o, 7) * 6.0f;
        float fg  = adq (o, 8) * 3.0f;
        float shm = adq (o, 9) * 0.7f;
        float shr = adq (o, 10);
        float dec = adq (o, 11) * adq (o, 11) * 8.0f;
        float t   = voices.at (vi).ads.at (sb + 385);
        float ss  = 0.0f;
        int   hi  = 0;

        for (int n = 1; n <= 64; ++n)
        {
            float tg = 0.0f;
            float fn = float (n) * f0 * sqrt (1.0f + inh * float (n * n));

            if (n <= cnt && fn < 0.45f * sr)
            {
                float a = adShape (shA, n, f0);

                if (mo > 0.0f)
                    a = a * (1.0f - mo) + adShape (shB, n, f0) * mo;

                a *= float (pow (float (n), -ex));
                a *= (n - (n / 2) * 2) == 1 ? 1.0f + odd : 1.0f - odd;

                if (fg > 0.0f)
                {
                    float d = (float (log (float (n))) * 1.442695f - fc) / 0.35f;
                    a *= 1.0f + fg * float (exp (-0.5f * d * d));
                }

                if (dec > 0.0f)
                    a *= float (exp (-t * dec * float (n - 1) / float (cnt)));

                if (shm > 0.0f)
                    a *= max (1.0f + shm * float (sin (6.2831853f * shr * t + float (n) * 1.9f)), 0.0f);

                tg = max (a, 0.0f);
            }

            voices.at (vi).ads.at (sb + 320 + n - 1) = tg;
            ss += tg * tg;

            if (tg > 0.0f || voices.at (vi).ads.at (sb + 256 + n - 1) > 0.001f)
                hi = n;

            float w = 6.2831853f * min (fn, 0.49f * sr) / sr;
            voices.at (vi).ads.at (sb + 128 + n - 1) = float (sin (w));
            voices.at (vi).ads.at (sb + 192 + n - 1) = float (cos (w));
        }

        voices.at (vi).ads.at (sb + 386) = float (hi);
        voices.at (vi).ads.at (sb + 387) = 0.45f / sqrt (ss * 0.5f + 0.000001f);
        voices.at (vi).ads.at (sb + 385) = t + 32.0f / sr;
    }
F2 adStep (int vi, int o, float freq)
    {
        float sr  = float (sampleRate);
        int   sb  = o * 512;
        int   cnt = int (voices.at (vi).ads.at (sb + 384));

        if (cnt <= 0)
        {
            adUpdate (vi, o, freq, sr);
            cnt = 32;

            
            for (int n = 0; n < 64; ++n)
            {
                float s = voices.at (vi).ads.at (sb + n);
                float c = voices.at (vi).ads.at (sb + 64 + n);
                float r = 1.0f / sqrt (s * s + c * c + 0.0000001f);
                voices.at (vi).ads.at (sb + n) = s * r;
                voices.at (vi).ads.at (sb + 64 + n) = c * r;
            }
        }

        voices.at (vi).ads.at (sb + 384) = float (cnt - 1);

        int   hi   = int (voices.at (vi).ads.at (sb + 386));
        float sOdd = 0.0f;
        float sEvn = 0.0f;

        for (int n = 0; n < hi; ++n)
        {
            float s  = voices.at (vi).ads.at (sb + n);
            float c  = voices.at (vi).ads.at (sb + 64 + n);
            float ds = voices.at (vi).ads.at (sb + 128 + n);
            float dc = voices.at (vi).ads.at (sb + 192 + n);
            float am = voices.at (vi).ads.at (sb + 256 + n);
            float ns = s * dc + c * ds;
            float nc = c * dc - s * ds;
            am += (voices.at (vi).ads.at (sb + 320 + n) - am) * 0.04f;
            voices.at (vi).ads.at (sb + n) = ns;
            voices.at (vi).ads.at (sb + 64 + n) = nc;
            voices.at (vi).ads.at (sb + 256 + n) = am;

            if ((n - (n / 2) * 2) == 0)
                sOdd += ns * am;
            else
                sEvn += ns * am;
        }

        float g  = voices.at (vi).ads.at (sb + 387);
        float wd = adq (o, 13);
        float yL = g * (sOdd * (1.0f + wd) + sEvn * (1.0f - wd)) * 0.5f;
        float yR = g * (sOdd * (1.0f - wd) + sEvn * (1.0f + wd)) * 0.5f;
        float dr = adq (o, 12);

        if (dr > 0.001f)
        {
            float gd  = 1.0f + dr * 6.0f;
            float nrm = 1.0f / float (tanh (gd));
            yL = float (tanh (yL * gd)) * nrm;
            yR = float (tanh (yR * gd)) * nrm;
        }

        return F2 (clamp (yL, -2.0f, 2.0f), clamp (yR, -2.0f, 2.0f));
    }
void spSet (int o, int j, float v)
    {
        spP.at (o * 16 + j) = v;
    }
float spq (int o, int j)
    {
        float v = spP.at (o * 16 + j);
        float m = vmod.at (1116 + 16 * o + j);

        if (m != 0.0f)
        {
            v += m * 0.5f * (spHi.at (j) - spLo.at (j));
            v = clamp (v, spLo.at (j), spHi.at (j));
        }

        return v;
    }
void spInvalidate (int o)
    {
        for (int e = 0; e < 8; ++e)
            spKey.at (o * 8 + e) = 0;
    }
void spNoteOn (int vi, int o)
    {
        if (int (op.at (o * 64) + 0.5f) != 11)
            return;

        for (int i = 0; i < 512; ++i)
            voices.at (vi).sps.at (o * 512 + i) = 0.0f;

        for (int n = 0; n < 64; ++n)
            voices.at (vi).sps.at (o * 512 + 64 + n) = 1.0f;
    }
void spFft()
    {
        if (! spTwOk)
        {
            for (int i = 0; i < 1024; ++i)
            {
                spCos.at (i) = float (cos (6.283185307179586 * double (i) / 2048.0));
                spSin.at (i) = float (-sin (6.283185307179586 * double (i) / 2048.0));
            }

            spTwOk = true;
        }

        int j = 0;

        for (int i = 0; i < 2047; ++i)
        {
            if (i < j)
            {
                float tr = spRe.at (i);
                float ti = spIm.at (i);
                spRe.at (i) = spRe.at (j);
                spIm.at (i) = spIm.at (j);
                spRe.at (j) = tr;
                spIm.at (j) = ti;
            }

            int k = 1024;

            while (k <= j)
            {
                j -= k;
                k = k / 2;
            }

            j += k;
        }

        for (int len = 2; len <= 2048; len = len * 2)
        {
            int half = len / 2;
            int step = 2048 / len;

            for (int i = 0; i < 2048; i += len)
            {
                for (int k = 0; k < half; ++k)
                {
                    float wr = spCos.at (k * step);
                    float wi = spSin.at (k * step);
                    int   a  = i + k;
                    int   b  = a + half;
                    float xr = spRe.at (b) * wr - spIm.at (b) * wi;
                    float xi = spRe.at (b) * wi + spIm.at (b) * wr;
                    spRe.at (b) = spRe.at (a) - xr;
                    spIm.at (b) = spIm.at (a) - xi;
                    spRe.at (a) = spRe.at (a) + xr;
                    spIm.at (a) = spIm.at (a) + xi;
                }
            }
        }
    }
int spFrame (int o, int q)
    {
        int e    = o * 8 + ((q * 5) & 7);
        int base = e * 1024;

        if (spKey.at (e) == q + 1)
            return base;

        int   len   = smpLen.at (o);
        int   start = clamp (q * 1024, 0, max (len - 2048, 0));
        float sr    = float (sampleRate);
        int   sb    = o * 524288;

        for (int i = 0; i < 2048; ++i)
        {
            int   p = start + i;
            float w = 0.5f - 0.5f * float (cos (6.283185307179586 * double (i) / 2048.0));
            spRe.at (i) = p < len ? smMono (o, p) * w : 0.0f;
            spIm.at (i) = 0.0f;
        }

        spFft();

        for (int k = 0; k < 1024; ++k)
            spRe.at (k) = spRe.at (k) * spRe.at (k) + spIm.at (k) * spIm.at (k);

        
        for (int i = 0; i < 240; ++i)
        {
            float f   = 20.0f * float (pow (2.0f, float (i) / 24.0f));
            float bin = f * 2048.0f / sr;
            float hw  = max (bin * 0.0145f, 0.5f);
            int   lo  = clamp (int (bin - hw), 0, 1023);
            int   hi  = clamp (int (bin + hw) + 1, lo, 1023);
            float s   = 0.0f;

            for (int k = lo; k <= hi; ++k)
                s += spRe.at (k);

            s = s / float (hi - lo + 1) + 0.0000000001f;
            spIm.at (i) = s;
        }

        spCum.at (0) = 0.0f;

        for (int i = 0; i < 240; ++i)
            spCum.at (i + 1) = spCum.at (i) + spIm.at (i);

        for (int lv = 0; lv < 4; ++lv)
        {
            int h = lv == 0 ? 0 : (lv == 1 ? 4 : (lv == 2 ? 12 : 36));

            for (int i = 0; i < 256; ++i)
            {
                int   ii = min (i, 239);
                int   a  = max (ii - h, 0);
                int   b  = min (ii + h, 239);
                float m  = (spCum.at (b + 1) - spCum.at (a)) / float (b - a + 1);
                spEnv.at (base + lv * 256 + i) = sqrt (max (m, 0.0f));
            }
        }

        spKey.at (e) = q + 1;
        return base;
    }
float spEnvAt (int base, float gi, float bl)
    {
        int   i0 = clamp (int (gi), 0, 238);
        float fi = clamp (gi - float (i0), 0.0f, 1.0f);
        int   l0 = clamp (int (bl), 0, 2);
        float fl = clamp (bl - float (l0), 0.0f, 1.0f);
        int   b0 = base + l0 * 256 + i0;
        float a  = spEnv.at (b0) * (1.0f - fi) + spEnv.at (b0 + 1) * fi;
        float b  = spEnv.at (b0 + 256) * (1.0f - fi) + spEnv.at (b0 + 257) * fi;
        return a * (1.0f - fl) + b * fl;
    }
void spUpdate (int vi, int o, float f0, float sr)
    {
        int   sb   = o * 512;
        int   cnt  = clamp (int (4.0f * float (pow (16.0f, spq (o, 8))) + 0.5f), 1, 64);
        bool  reS  = spq (o, 0) < 0.5f;
        float p1   = spq (o, 1);
        float p2   = spq (o, 2);
        float mo   = spq (o, 3);
        float scan = spq (o, 4);
        float blur = spq (o, 5);
        float shf  = spq (o, 6);
        float tilt = spq (o, 7) * 1.2f;
        float odd  = spq (o, 9);
        float comb = spq (o, 10);
        float cont = spq (o, 11);
        float jit  = spq (o, 12);
        float inh  = spq (o, 13) * spq (o, 13) * 0.02f;
        float vel  = clamp (voices.at (vi).velRaw, 0.0f, 1.0f);
        float t    = voices.at (vi).sps.at (sb + 385);
        int   len  = smpLen.at (o);
        bool  have = reS && smpHas.at (o) && len > 8;
        float bl   = blur * 3.0f;
        float sh   = float (pow (2.0f, shf));
        int   cp   = 2 + clamp (int (comb * 6.9f), 0, 6);
        float ss   = 0.0f;
        float amax = 0.0f;
        int   hi   = 0;
        int   qa0  = 0;
        int   qa1  = 0;
        int   qb0  = 0;
        int   qb1  = 0;
        float fa   = 0.0f;
        float fb   = 0.0f;
        int   baseA0 = 0;
        int   baseA1 = 0;
        int   baseB0 = 0;
        int   baseB1 = 0;

        if (have)
        {
            float adv = scan * t * sr / float (len);
            float vp  = vel * spq (o, 15);
            float pa  = p1 + vp + adv;
            float pb  = p2 + vp + adv;

            if (pa > 1.0f || pa < 0.0f)
                pa = pa - float (floor (pa));

            if (pb > 1.0f || pb < 0.0f)
                pb = pb - float (floor (pb));

            int   mq  = max ((len - 2048) / 1024, 0);
            float qa  = pa * float (max (len - 2048, 0)) / 1024.0f;
            float qb  = pb * float (max (len - 2048, 0)) / 1024.0f;
            qa0 = clamp (int (qa), 0, mq);
            qa1 = min (qa0 + 1, mq);
            fa  = qa - float (int (qa));
            qb0 = clamp (int (qb), 0, mq);
            qb1 = min (qb0 + 1, mq);
            fb  = qb - float (int (qb));
            baseA0 = spFrame (o, qa0);
            baseA1 = spFrame (o, qa1);

            if (mo > 0.001f)
            {
                baseB0 = spFrame (o, qb0);
                baseB1 = spFrame (o, qb1);
            }
        }

        
        for (int n = 1; n <= 64; ++n)
        {
            float tg = 0.0f;
            float fn = float (n) * f0 * sqrt (1.0f + inh * float (n * n));

            if (n <= cnt && fn < 0.45f * sr && (have || ! reS))
            {
                float fe = float (n) * f0 / sh;
                float a  = 0.0f;

                if (have)
                {
                    float gi = float (log (max (fe, 1.0f) / 20.0f)) * 1.442695f * 24.0f;

                    if (gi >= 0.0f && gi < 239.0f)
                    {
                        float eA = spEnvAt (baseA0, gi, bl) * (1.0f - fa) + spEnvAt (baseA1, gi, bl) * fa;
                        a = eA;

                        if (mo > 0.001f)
                        {
                            float eB = spEnvAt (baseB0, gi, bl) * (1.0f - fb) + spEnvAt (baseB1, gi, bl) * fb;
                            a = eA * (1.0f - mo) + eB * mo;
                        }
                    }
                }
                else
                {
                    float c1 = 100.0f * float (pow (2.0f, p1 * 6.6f));
                    float c2 = 100.0f * float (pow (2.0f, p2 * 6.6f));
                    float sg = 0.12f + blur * 0.9f;
                    float l  = float (log (max (fe, 1.0f))) * 1.442695f;
                    float d1 = (l - float (log (c1)) * 1.442695f) / sg;
                    float d2 = (l - float (log (c2)) * 1.442695f) / sg;
                    a = (1.0f - mo) * float (exp (-0.5f * d1 * d1)) + mo * float (exp (-0.5f * d2 * d2)) + 0.03f / sqrt (float (n));
                    a *= 1.0f / sqrt (float (n));
                }

                a *= float (pow (float (n), tilt));
                a *= (n - (n / 2) * 2) == 1 ? 1.0f + odd : 1.0f - odd;

                if (comb > 0.0f && (n - (n / cp) * cp) == 0)
                    a *= max (1.0f - comb * 4.0f, 0.0f);

                if (jit > 0.0f)
                    a *= max (1.0f + 0.6f * jit * float (sin (6.2831853f * (0.7f + 0.13f * float (n)) * t + float (n) * 2.1f)), 0.0f);

                tg = max (a, 0.0f);
                amax = max (amax, tg);
            }

            voices.at (vi).sps.at (sb + 320 + n - 1) = tg;
        }

        
        for (int n = 1; n <= 64; ++n)
        {
            float tg = voices.at (vi).sps.at (sb + 320 + n - 1);
            float fn = float (n) * f0 * sqrt (1.0f + inh * float (n * n));

            if (tg > 0.0f && cont > 0.0f && amax > 0.0f)
                tg = amax * float (pow (tg / amax, 1.0f + cont * 2.5f));

            voices.at (vi).sps.at (sb + 320 + n - 1) = tg;
            ss += tg * tg;

            if (tg > 0.0f || voices.at (vi).sps.at (sb + 256 + n - 1) > 0.001f)
                hi = n;

            float w = 6.2831853f * min (fn, 0.49f * sr) / sr;
            voices.at (vi).sps.at (sb + 128 + n - 1) = float (sin (w));
            voices.at (vi).sps.at (sb + 192 + n - 1) = float (cos (w));
        }

        voices.at (vi).sps.at (sb + 386) = float (hi);
        voices.at (vi).sps.at (sb + 387) = 0.45f / sqrt (ss * 0.5f + 0.000001f);
        voices.at (vi).sps.at (sb + 385) = t + 32.0f / sr;
    }
F2 spStep (int vi, int o, float freq)
    {
        float sr  = float (sampleRate);
        int   sb  = o * 512;
        int   cnt = int (voices.at (vi).sps.at (sb + 384));

        if (cnt <= 0)
        {
            spUpdate (vi, o, freq, sr);
            cnt = 32;

            for (int n = 0; n < 64; ++n)
            {
                float s = voices.at (vi).sps.at (sb + n);
                float c = voices.at (vi).sps.at (sb + 64 + n);
                float r = 1.0f / sqrt (s * s + c * c + 0.0000001f);
                voices.at (vi).sps.at (sb + n) = s * r;
                voices.at (vi).sps.at (sb + 64 + n) = c * r;
            }
        }

        voices.at (vi).sps.at (sb + 384) = float (cnt - 1);

        int   hi   = int (voices.at (vi).sps.at (sb + 386));
        float sOdd = 0.0f;
        float sEvn = 0.0f;

        for (int n = 0; n < hi; ++n)
        {
            float s  = voices.at (vi).sps.at (sb + n);
            float c  = voices.at (vi).sps.at (sb + 64 + n);
            float ds = voices.at (vi).sps.at (sb + 128 + n);
            float dc = voices.at (vi).sps.at (sb + 192 + n);
            float am = voices.at (vi).sps.at (sb + 256 + n);
            float ns = s * dc + c * ds;
            float nc = c * dc - s * ds;
            am += (voices.at (vi).sps.at (sb + 320 + n) - am) * 0.04f;
            voices.at (vi).sps.at (sb + n) = ns;
            voices.at (vi).sps.at (sb + 64 + n) = nc;
            voices.at (vi).sps.at (sb + 256 + n) = am;

            if ((n - (n / 2) * 2) == 0)
                sOdd += ns * am;
            else
                sEvn += ns * am;
        }

        float g  = voices.at (vi).sps.at (sb + 387);
        float wd = (spq (o, 14) - 0.5f) * 2.0f;
        float yL = g * (sOdd * (1.0f + wd) + sEvn * (1.0f - wd)) * 0.5f;
        float yR = g * (sOdd * (1.0f - wd) + sEvn * (1.0f + wd)) * 0.5f;

        return F2 (clamp (yL, -2.0f, 2.0f), clamp (yR, -2.0f, 2.0f));
    }
void bpSet (int o, int j, float v)
    {
        bpP.at (o * 16 + j) = v;
    }
float bpq (int o, int j)
    {
        float v = bpP.at (o * 16 + j);
        float m = vmod.at (1488 + 16 * o + j);

        if (m != 0.0f)
        {
            v += m * 0.5f * (bpHi.at (j) - bpLo.at (j));
            v = clamp (v, bpLo.at (j), bpHi.at (j));
        }

        return v;
    }
float bpGet (int vi, int i)
    {
        return voices.at (vi).bps.at (i);
    }
void bpPut (int vi, int i, float v)
    {
        voices.at (vi).bps.at (i) = v;
    }
void bpNoteOn (int vi, int o)
    {
        if (int (op.at (o * 64) + 0.5f) != 13)
            return;

        for (int i = 0; i < 192; ++i)
            voices.at (vi).bps.at (o * 192 + i) = 0.0f;

        for (int i = 0; i < 18432; ++i)
            voices.at (vi).bpd.at (o * 18432 + i) = 0.0f;

        voices.at (vi).bps.at (o * 192) = 1.0f;
    }
float bpReed (int sh, float ph)
    {
        float tp = 6.2831853f;

        if (sh == 0)  return ph < 0.12f ? 0.5f - 0.5f * float (cos (tp * ph / 0.12f)) : 0.0f;
        if (sh == 1)  return ph < 0.3f ? 0.5f - 0.5f * float (cos (tp * ph / 0.3f)) : 0.0f;
        if (sh == 2)  return float (exp (-6.0f * ph));
        if (sh == 3)  return float (exp (-14.0f * ph));
        if (sh == 4)  return ph < 0.35f ? float (sin (3.1415927f * ph / 0.35f)) : 0.0f;
        if (sh == 5)  return ph < 0.2f ? ph / 0.2f : (ph < 0.4f ? (0.4f - ph) / 0.2f : 0.0f);
        if (sh == 6)  return (ph < 0.1f ? 0.5f - 0.5f * float (cos (tp * ph / 0.1f)) : 0.0f) + (ph >= 0.5f && ph < 0.6f ? 0.6f * (0.5f - 0.5f * float (cos (tp * (ph - 0.5f) / 0.1f))) : 0.0f);
        if (sh == 7)  return (ph < 0.08f ? 1.0f - ph / 0.08f : 0.0f) + 0.35f * (ph < 0.5f ? 1.0f - 2.0f * ph : 0.0f);
        float s = float (sin (tp * ph));
        return s > 0.0f ? s * s * s : 0.0f;
    }
float bpPipe (int vi, int o, int p, float f, bool upd, float amp)
    {
        int   sb   = o * 192;
        int   pb   = sb + 20 + 20 * p;
        int   db   = o * 18432 + (p == 0 ? 0 : 5120 + 4096 * (p - 1));
        float sr   = float (sampleRate);
        float tp   = 6.2831853f;
        float bore = bpq (o, 5);
        float gT   = 0.93f + 0.065f * bore;

        if (upd)
        {
            float a0   = 0.1f + 0.4f * bore;
            float w0   = tp * f / sr;
            float rest = clamp (sr / f - wgLpDelay (a0, w0), 2.0f, 2600.0f);
            bpPut (vi, pb + 1, rest);
            bpPut (vi, pb + 3, min (gT / wgLpGain (a0, w0), 0.99995f));
            bpPut (vi, pb + 4, a0);
        }

        float M   = bpGet (vi, pb + 1);
        float g   = bpGet (vi, pb + 3);
        float a   = bpGet (vi, pb + 4);
        int   w   = int (bpGet (vi, pb));
        int   li  = int (floor (M));
        float fr  = M - float (li);
        float fl  = bpq (o, 6);
        float nz  = nextNoise();
        float nlp = bpGet (vi, pb + 9);
        nlp += 0.002f * (nz - nlp);
        bpPut (vi, pb + 9, nlp);

        
        float ph = bpGet (vi, pb + 7) + f * (1.0f + fl * 0.6f * nlp) / sr;
        ph -= floor (ph);
        bpPut (vi, pb + 7, ph);
        float reed = bpReed (int (bpq (o, 1) + 0.5f), ph) * (1.0f + fl * 3.0f * nlp) * amp;

        
        float l0  = voices.at (vi).bpd.at (db + ((w - li) & 4095));
        float l1  = voices.at (vi).bpd.at (db + ((w - li - 1) & 4095));
        float v   = l0 + (l1 - l0) * fr;
        float lp  = (1.0f - a) * v + a * bpGet (vi, pb + 5);
        bpPut (vi, pb + 5, lp);
        float air = bpq (o, 7) * 0.12f * nz;
        voices.at (vi).bpd.at (db + (w & 4095)) = clamp (lp * g + air * (1.0f - gT), -4.0f, 4.0f);

        
        int Mt = clamp (int (bpq (o, 4) * M) + 1, 1, max (li - 1, 1));
        float ex = (1.0f - gT) * 0.9f + 0.02f;
        int ti = db + ((w - Mt) & 4095);
        voices.at (vi).bpd.at (ti) = voices.at (vi).bpd.at (ti) + reed * ex;

        float tap = voices.at (vi).bpd.at (ti);
        float dbl = bpq (o, 2);
        float cn  = bpq (o, 3);
        float y   = (1.0f - dbl) * tap + dbl * v;

        if (cn > 0.001f)
        {
            int   mh   = int (M * 0.5f);
            float tapO = 0.7f * (tap - voices.at (vi).bpd.at (db + ((w - Mt - mh) & 4095)));
            float endO = 0.7f * (v - voices.at (vi).bpd.at (db + ((w - li - mh) & 4095)));
            y = (1.0f - cn) * y + cn * ((1.0f - dbl) * tapO + dbl * endO);
        }

        bpPut (vi, pb, float ((w + 1) & 65535));
        return y;
    }
F2 bpStep (int vi, int o, float freq)
    {
        int   sb  = o * 192;
        float sr  = float (sampleRate);
        float tp  = 6.2831853f;
        int   cnt = int (bpGet (vi, sb + 2));
        bool  upd = cnt <= 0;
        float t   = bpGet (vi, sb + 1);
        int   key = int (bpq (o, 12) + 0.5f);

        if (upd)
        {
            float dt = 16.0f / sr;
            float n  = 69.0f + 12.0f * float (log (clamp (freq, 8.0f, sr * 0.3f) / 440.0f)) / 0.6931472f;
            int   nr = int (floor (n + 0.5f));
            int   pc = ((nr - key) % 12 + 12) % 12;
            int   sc = int (bpq (o, 0) + 0.5f);
            float ct = sc == 1 ? bpJust.at (pc) : (sc == 2 ? bpHigh.at (pc) : 0.0f);

            
            float vph = bpGet (vi, sb + 7) + 5.5f * dt;
            vph -= floor (vph);
            bpPut (vi, sb + 7, vph);
            float vs  = 0.5f + 0.5f * clamp (2.0f * float (sin (tp * vph)), -1.0f, 1.0f);
            float bph = bpGet (vi, sb + 8) + 0.25f * dt;
            bph -= floor (bph);
            bpPut (vi, sb + 8, bph);
            float bump = bph > 0.85f ? float (sin (3.1415927f * (bph - 0.85f) / 0.15f)) : 0.0f;
            float st   = -bpq (o, 14) * 0.7f * (1.0f - vs) - bpq (o, 15) * 0.8f * bump * bump;
            bpPut (vi, sb + 3, clamp (freq, 8.0f, sr * 0.3f) * float (pow (2.0f, (ct * 0.01f + st) / 12.0f)));

            int chord = int (bpq (o, 11) + 0.5f);

            if (chord > 0)
            {
                float stk = 0.05f + 0.9f * bpq (o, 13);
                float fl  = bpq (o, 6);

                for (int d = 0; d < 3; ++d)
                {
                    float semi = bpChord.at ((chord - 1) * 3 + d);
                    int   dpc  = int (semi + 0.5f) % 12;
                    float dct  = sc == 1 ? bpJust.at (dpc) : (sc == 2 ? bpHigh.at (dpc) : 0.0f);
                    float midi = 36.0f + float (key) + semi;
                    float fd   = 440.0f * float (pow (2.0f, (midi - 69.0f + dct * 0.01f) / 12.0f));
                    float off  = -(2.5f + 1.3f * float (d)) * float (exp (-t / (sr * stk * 0.6f)));
                    float dr   = d > 0 ? fl * 0.0015f * float (sin (tp * (0.09f + 0.07f * float (d)) * t / sr)) : 0.0f;
                    bpPut (vi, sb + 4 + d, min (fd * float (pow (2.0f, off / 12.0f)) * (1.0f + dr), sr * 0.3f));
                }
            }

            cnt = 16;
        }

        bpPut (vi, sb + 2, float (cnt - 1));
        bpPut (vi, sb + 1, t + 1.0f);

        float y = bpPipe (vi, o, 0, bpGet (vi, sb + 3), upd, 1.0f) * 2.4f;

        
        float cm = bpq (o, 8);

        if (cm > 0.001f)
        {
            int   cd = clamp (int (sr / (100.0f * float (pow (80.0f, bpq (o, 9))))), 2, 1000);
            int   cw = int (bpGet (vi, sb + 13));
            int   cb = o * 18432 + 4096;
            float dl = voices.at (vi).bpd.at (cb + ((cw - cd) & 1023));
            voices.at (vi).bpd.at (cb + (cw & 1023)) = y;
            bpPut (vi, sb + 13, float ((cw + 1) & 65535));
            y = y * (1.0f - 0.5f * cm) + cm * 0.7f * dl;
        }

        float dL = 0.0f;
        float dR = 0.0f;
        int   ch = int (bpq (o, 11) + 0.5f);
        float dv = bpq (o, 10);

        if (ch > 0 && dv > 0.001f)
        {
            float stk = 0.05f + 0.9f * bpq (o, 13);

            for (int d = 0; d < 3; ++d)
            {
                float amp = 1.0f - float (exp (-t / (sr * stk * 0.4f)));
                float yd  = bpPipe (vi, o, 1 + d, bpGet (vi, sb + 4 + d), upd, amp) * 2.4f;
                float pan = (float (d) - 1.0f) * 0.35f;
                dL += yd * (1.0f - max (pan, 0.0f));
                dR += yd * (1.0f + min (pan, 0.0f));
            }

            dL *= dv * 0.6f;
            dR *= dv * 0.6f;
        }

        
        float xl = y + dL;
        float xr = y + dR;
        float yl = xl - bpGet (vi, sb + 9) + 0.995f * bpGet (vi, sb + 10);
        float yr = xr - bpGet (vi, sb + 11) + 0.995f * bpGet (vi, sb + 12);
        bpPut (vi, sb + 9, xl);
        bpPut (vi, sb + 10, yl);
        bpPut (vi, sb + 11, xr);
        bpPut (vi, sb + 12, yr);
        return F2 (clamp (yl, -2.0f, 2.0f), clamp (yr, -2.0f, 2.0f));
    }
float smMono (int o, int idx)
    {
        int i = o * 524288 + clamp (idx, 0, 524288 - 1);
        if (smSt.at (o))
            return (smpBuf.at (i) + smBufR.at (i)) * 0.5f;
        return smpBuf.at (i);
    }
void swSet (int o, int j, float v)
    {
        swP.at (o * 16 + j) = v;
    }
float swq (int o, int j)
    {
        return swP.at (o * 16 + j);
    }
float swGet (int vi, int i)
    {
        return voices.at (vi).sws.at (i);
    }
void swPut (int vi, int i, float v)
    {
        voices.at (vi).sws.at (i) = v;
    }
void swNoteOn (int vi, int o)
    {
        if (int (op.at (o * 64) + 0.5f) != 14)
            return;

        int   sb    = o * 128;
        float bound = 0.15f + 1.35f * swq (o, 5);

        for (int i = 0; i < 128; ++i)
            voices.at (vi).sws.at (sb + i) = 0.0f;

        
        for (int k = 1; k < 16; ++k)
            voices.at (vi).sws.at (sb + k) = bound * 0.8f * nextNoise();
    }
void swControl (int vi, int o, int n)
    {
        int   sb    = o * 128;
        float sr    = float (sampleRate);
        float ord   = swq (o, 1);
        float rep   = swq (o, 2);
        float wan   = swq (o, 3);
        float spd   = swq (o, 4);
        float spr   = swq (o, 5);
        float tilt  = swq (o, 6);
        float str   = swq (o, 7);
        float shim  = swq (o, 8);
        float wid   = swq (o, 9);
        float ts    = 1.0f + 24.0f * spd;
        float dtau  = 16.0f / sr * ts;
        float bound = 0.15f + 1.35f * spr;
        float damp  = max (0.0f, 1.0f - 4.0f * float (sqrt (max (ord, 0.05f))) * dtau);
        float expo  = 1.0f + 0.2f * str;
        float e     = 1.0f - 0.8f * tilt;
        float kick  = 1.2f * wan * float (sqrt (dtau));
        float K     = 4.0f * ord;
        float sumsq = 0.0f;
        float rPrev = 1.0f;

        for (int k = 0; k < n; ++k)
        {
            float tk = float (pow (float (k + 1), expo));
            float xk = swGet (vi, sb + k);
            float vk = swGet (vi, sb + 16 + k);

            if (k > 0)
            {
                float rk = tk + xk;
                float tn = k + 1 < n ? float (pow (float (k + 2), expo)) + swGet (vi, sb + k + 1) : rk + 3.0f;
                float gdn = max (rk - rPrev, 0.2f);
                float gup = max (tn - rk, 0.2f);
                float a   = -K * xk + rep * 3.0f * (1.0f / (gdn * gdn) - 1.0f / (gup * gup));
                vk += clamp (a, -30.0f, 30.0f) * dtau + kick * nextNoise();
                vk *= damp;
                xk += vk * dtau;

                if (xk > bound)               { xk = bound;  vk = 0.0f; }
                else if (xk < -bound)         { xk = -bound; vk = 0.0f; }

                if (tk + xk < 1.2f)           { xk = 1.2f - tk; vk = 0.0f; }
            }
            else
            {
                xk = 0.0f;
                vk = 0.0f;
            }

            swPut (vi, sb + k, xk);
            swPut (vi, sb + 16 + k, vk);
            swPut (vi, sb + 48 + k, tk + xk);
            rPrev = tk + xk;

            float amp = float (pow (float (k + 1), -e)) * (1.0f + shim * clamp (vk * 0.4f, -0.9f, 0.9f));
            swPut (vi, sb + 64 + k, amp);
            sumsq += amp * amp;
        }

        float g = 0.55f / float (sqrt (max (sumsq, 0.000001f)));

        for (int k = 0; k < n; ++k)
        {
            float amp = swGet (vi, sb + 64 + k) * g * 1.4142f;
            float th  = (swPan.at (k) * wid + 1.0f) * 0.7853982f;
            swPut (vi, sb + 64 + k, amp * float (cos (th)));
            swPut (vi, sb + 80 + k, amp * float (sin (th)));
        }
    }
F2 swStep (int vi, int o, float freq)
    {
        int   sb  = o * 128;
        int   n   = clamp (int (swq (o, 0) + 0.5f), 2, 16);
        int   cnt = int (swGet (vi, sb + 96));

        if (cnt <= 0)
        {
            swControl (vi, o, n);
            cnt = 16;
        }

        swPut (vi, sb + 96, float (cnt - 1));

        float fn = freq / float (sampleRate);
        float yl = 0.0f;
        float yr = 0.0f;

        for (int k = 0; k < n; ++k)
        {
            float inc = fn * swGet (vi, sb + 48 + k);
            float ph  = swGet (vi, sb + 32 + k) + inc;
            ph -= floor (ph);
            swPut (vi, sb + 32 + k, ph);

            if (inc < 0.45f)
            {
                float s = float (sin (6.2831853f * ph));
                yl += s * swGet (vi, sb + 64 + k);
                yr += s * swGet (vi, sb + 80 + k);
            }
        }

        return F2 (clamp (yl, -2.0f, 2.0f), clamp (yr, -2.0f, 2.0f));
    }
void phySet (int o, int j, float v)
    {
        phyP.at (o * 32 + j) = v;
    }
float phq (int o, int pb, int j)
    {
        float v = phyP.at (pb + j);
        float m = vmod.at (258 + 31 * o + j);

        if (m != 0.0f)
        {
            if (phLog.at (j) > 0.5f)
                v *= float (pow (2.0f, m * 4.0f));
            else
                v += m * 0.5f * (phHi.at (j) - phLo.at (j));

            v = clamp (v, phLo.at (j), phHi.at (j));
        }

        return v;
    }
float junoBlep (float t, float dt)
    {
        if (t < dt)
        {
            float x = t / dt;
            return x + x - x * x - 1.0f;
        }

        if (t > 1.0f - dt)
        {
            float x = (t - 1.0f) / dt;
            return x * x + x + x + 1.0f;
        }

        return 0.0f;
    }
float junoPulse (float q, float w, float dt)
    {
        float wp = q - w;
        if (wp < 0.0f) wp += 1.0f;
        return (q < w ? 1.0f : -1.0f) + junoBlep (q, dt) - junoBlep (wp, dt);
    }
float junoRamp (float q, float dt)
    {
        return 2.0f * q - 1.0f - junoBlep (q, dt);
    }
F2 junoStep (int vi, int o, float freq, float pm)
    {
        float sr = float (sampleRate);
        int   pb = o * 32;
        int   ui = o * 16;
        int   n  = uniCnt.at (o);

        
        double lph = double (voices.at (vi).phs.at (1842 + o));
        lph += double (phq (o, pb, 20)) * period;
        if (lph >= 1.0) lph -= 1.0;
        voices.at (vi).phs.at (1842 + o) = float (lph);
        float tri = float (lph < 0.5 ? lph * 4.0 - 1.0 : 3.0 - lph * 4.0);

        int   rg = clamp (int (phq (o, pb, 23) + 0.5f), 0, 2);
        float fb = freq * (rg == 0 ? 0.5f : (rg == 2 ? 2.0f : 1.0f)) * (1.0f + phq (o, pb, 30) * 0.0293f * tri);
        float dA = phq (o, pb, 24) * 0.0046f + opv (o, 28) * 0.007f;

        
        int   src = clamp (int (phq (o, pb, 29) + 0.5f), 0, 2);
        float dep = clamp (phq (o, pb, 19), 0.0f, 1.0f);
        float mod = src == 0 ? tri : (src == 1 ? voices.at (vi).env * 2.0f - 1.0f : 0.0f);
        float w   = clamp (phq (o, pb, 18) + dep * 0.45f * mod, 0.05f, 0.95f);

        float sawL = phq (o, pb, 16);
        float pulL = phq (o, pb, 17);
        float sl   = clamp (phq (o, pb, 21), 0.0f, 1.0f);
        int   stp  = clamp (int (phq (o, pb, 27) + 0.5f), 0, 4);
        int   ptp  = clamp (int (phq (o, pb, 26) + 0.5f), 0, 2);
        int   btp  = clamp (int (phq (o, pb, 28) + 0.5f), 0, 5);
        float cv   = phq (o, pb, 25) * 4.0f;
        float sumL = 0.0f;
        float sumR = 0.0f;

        for (int j = 0; j < n; ++j)
        {
            float dr = uniDriftRaw (vi, o, j, dA > 0.0f);
            float f  = clamp (fb * uniRatio.at (ui + j) * (1.0f + dA * dr), 1.0f, sr * 0.45f);
            float dt = f * float (period);

            double ph = voices.at (vi).wtUPh.at (ui + j);
            float   rp = float (ph);

            if (pm != 0.0f)
            {
                rp = rp + pm;
                rp = rp - float (floor (rp));
            }

            
            float saw = 0.0f;

            if (sawL > 0.0f)
            {
                if (stp == 0 || stp == 4)
                {
                    float y = 2.0f * rp - 1.0f;

                    if (cv > 0.01f)
                        y = 2.0f * (float (exp (cv * rp)) - 1.0f) / (float (exp (cv)) - 1.0f) - 1.0f;

                    saw = y - junoBlep (rp, dt);

                    if (stp == 4)
                        saw = float (tanh (1.7f * saw)) * 1.12f;
                }
                else if (stp == 1)
                {
                    
                    float q  = rp < w ? rp / w : 1.0f;
                    float wp = rp - w;
                    if (wp < 0.0f) wp += 1.0f;
                    saw = (rp < w ? 2.0f * q - 1.0f : -1.0f) - 2.0f * junoBlep (wp, dt) * 0.5f + (1.0f - w) - 0.0f;
                    saw = saw * 0.9f;
                }
                else if (stp == 2)
                {
                    float q2 = rp * 2.0f;
                    q2 = q2 - float (floor (q2));
                    saw = 0.75f * junoRamp (rp, dt) + 0.25f * junoRamp (q2, dt * 2.0f);
                }
                else
                {
                    float q3 = rp * 3.0f;
                    q3 = q3 - float (floor (q3));
                    saw = 0.7f * junoRamp (rp, dt) + 0.3f * junoRamp (q3, dt * 3.0f);
                }
            }

            
            float pul = 0.0f;

            if (pulL > 0.0f)
                pul = junoPulse (rp, ptp == 0 ? w : (ptp == 1 ? 0.25f : 0.125f), dt);

            
            float s4  = voices.at (vi).phs.at (2240 + ui + j);
            float sub = 0.0f;

            if (sl > 0.0f)
            {
                float st = s4 - 2.0f * float (floor (s4 * 0.5f));
                float q2 = (rp + st) * 0.5f;
                float q4 = (rp + s4) * 0.25f;

                if (btp == 0)      sub = junoPulse (q2, 0.5f, dt * 0.5f);
                else if (btp == 1) sub = junoPulse (q2, 0.25f, dt * 0.5f);
                else if (btp == 2) sub = junoPulse (q4, 0.5f, dt * 0.25f);
                else if (btp == 3) sub = junoPulse (q4, 0.25f, dt * 0.25f);
                else if (btp == 4) sub = 0.5f * (junoPulse (q2, 0.5f, dt * 0.5f) + junoPulse (q4, 0.5f, dt * 0.25f));
                else               sub = q2 < 0.5f ? 4.0f * q2 - 1.0f : 3.0f - 4.0f * q2;
            }

            ph += double (f) * period;

            if (ph >= 1.0)
            {
                ph -= 1.0;
                s4 += 1.0f;
                if (s4 > 3.5f) s4 = 0.0f;
                voices.at (vi).phs.at (2240 + ui + j) = s4;
            }

            voices.at (vi).wtUPh.at (ui + j) = ph;

            float v = (saw * sawL + pul * pulL + sub * sl) * 0.5f;
            sumL += v * uniGL.at (ui + j);
            sumR += v * uniGR.at (ui + j);
        }

        
        float ln = voices.at (vi).phs.at (1848 + o);
        ln += 0.6f * (nextNoise() - ln);
        voices.at (vi).phs.at (1848 + o) = ln;
        float nz = ln * phq (o, pb, 22) * 0.5f;

        return F2 (sumL + nz, sumR + nz);
    }
float uniDriftRaw (int vi, int o, int j, bool active)
    {
        if (! active)
            return 0.0f;

        if (j == 0)
        {
            float cnt = voices.at (vi).phs.at (1836 + o);

            if (cnt <= 0.0f)
            {
                cnt = 2048.0f;

                for (int k = 0; k < 16; ++k)
                    voices.at (vi).phs.at (2048 + (o * 16 + k) * 2 + 1) = nextNoise();
            }

            voices.at (vi).phs.at (1836 + o) = cnt - 1.0f;
        }

        int   di = 2048 + (o * 16 + j) * 2;
        float v  = voices.at (vi).phs.at (di);
        v += 0.0006f * (voices.at (vi).phs.at (di + 1) - v);
        voices.at (vi).phs.at (di) = v;
        return v;
    }
float uniTap (int bb, int pos, float d)
    {
        float p  = float (pos) - d;
        int   i  = int (floor (p));
        float fr = p - float (i);
        float a  = gUniBuf.at (bb + (i & 4095));
        float b  = gUniBuf.at (bb + ((i + 1) & 4095));
        return a + (b - a) * fr;
    }
F2 uniGeneric (int vi, int o, float sL, float sR, bool stereo)
    {
        int   vo   = vi * 6 + o;
        int   bb   = vo * 4096;
        int   n    = clamp (uniCnt.at (o), 1, 16);
        float m    = stereo ? (sL + sR) * 0.5f : sL;
        float sd   = stereo ? (sL - sR) * 0.5f : 0.0f;
        int   pos  = gUniPos.at (vo);
        float wnd  = clamp (0.035f * float (sampleRate), 256.0f, 3800.0f);
        float invW = 1.0f / wnd;
        float udr  = clamp (opv (o, 28), 0.0f, 1.0f) * 0.007f;
        float oL   = 0.0f;
        float oR   = 0.0f;

        gUniBuf.at (bb + pos) = m;

        for (int j = 0; j < n; ++j)
        {
            int   si    = o * 16 + j;
            float ratio = uniRatio.at (si) * (1.0f + udr * uniDriftRaw (vi, o, j, udr > 0.0f));
            float v     = m;

            if (abs (ratio - 1.0f) > 0.00005f)
            {
                int   pi2 = vo * 16 + j;
                float phi = gUniPh.at (pi2) + (1.0f - ratio) * invW;
                phi -= float (floor (phi));
                gUniPh.at (pi2) = phi;

                float sn = float (sin (3.14159265f * phi));
                float w1 = sn * sn;
                float w2 = 1.0f - w1;
                float p2 = phi + 0.5f;
                if (p2 >= 1.0f) p2 -= 1.0f;
                v = uniTap (bb, pos, phi * wnd + 2.0f) * w1 + uniTap (bb, pos, p2 * wnd + 2.0f) * w2;
            }

            oL += v * uniGL.at (si);
            oR += v * uniGR.at (si);
        }

        gUniPos.at (vo) = (pos + 1) & 4095;
        return F2 (oL + sd, oR - sd);
    }
void uniGenReset (int vi, int o)
    {
        int vo = vi * 6 + o;

        for (int k = 0; k < 4096; ++k)
            gUniBuf.at (vo * 4096 + k) = 0.0f;

        for (int j = 0; j < 16; ++j)
            gUniPh.at (vo * 16 + j) = float (j) / 16.0f;
    }
void kickSet (int o, int j, float v)
    {
        kickP.at (o * 16 + j) = v;
    }
float kq (int o, int j)
    {
        float v = kickP.at (o * 16 + j);
        float m = vmod.at (444 + 16 * o + j);

        if (m != 0.0f)
        {
            if (kqLog.at (j) > 0.5f)
                v *= float (pow (2.0f, m * 4.0f));
            else
                v += m * 0.5f * (kqHi.at (j) - kqLo.at (j));

            v = clamp (v, kqLo.at (j), kqHi.at (j));
        }

        return v;
    }
void kickNoteOn (int vi, int o)
    {
        for (int i = 0; i < 8; ++i)
            voices.at (vi).phs.at (1900 + 8 * o + i) = 0.0f;
    }
float kickShape (int c, float x)
    {
        float a = abs (x);
        float s = 1.0f;

        if (c == 0)      s = min (a, 1.0f);
        else if (c == 1) s = float (tanh (a));
        else if (c == 2) s = float (atan (a)) * 0.63662f;
        else if (c == 3) s = float (log (1.0f + 4.0f * a)) * 0.62133f;
        else if (c == 4) s = 1.0f - float (exp (-2.0f * a));
        else
        {
            float u = min (a, 1.5f);
            s = u - 0.148148f * u * u * u;
        }

        return x < 0.0f ? -s : s;
    }
float kickStep (int vi, int o, float f0, float pm)
    {
        float sr = float (sampleRate);
        float dt = float (period);
        int   kb = 1900 + 8 * o;
        float t  = voices.at (vi).phs.at (kb);

        int   mode  = clamp (int (kq (o, 0) + 0.5f), 0, 3);
        float sweep = kq (o, 1);
        float tp    = max (kq (o, 2) * 0.001f / (1.0f + 3.0f * kq (o, 3)), 0.0005f);
        float dec   = kq (o, 4) * 0.001f;
        float tone  = kq (o, 5);
        float chr   = kq (o, 15);
        float fend  = clamp (f0 * float (pow (2.0f, kq (o, 13) / 12.0f)), 1.0f, sr * 0.4f);

        
        float env = float (exp (-t * 4.6f / dec));
        float oct = sweep * float (exp (-t / tp));

        if (mode == 1)      oct = sweep * (0.6f * float (exp (-t / tp)) + 0.4f * env * env);
        else if (mode == 2) oct = sweep * (0.7f * float (exp (-t / tp)) + 0.3f * float (exp (-t / (tp * 6.0f))));
        else if (mode == 3) oct = sweep * float (exp (-t / (tp * 3.0f)));

        float f  = min (fend * float (exp (oct * 0.693147f)), sr * 0.45f);
        float ph = voices.at (vi).phs.at (kb + 1) + f * dt;
        ph = ph - float (floor (ph));
        voices.at (vi).phs.at (kb + 1) = ph;
        float rp = ph + pm;
        rp = rp - float (floor (rp));
        float a2p = 6.2831853f * rp;

        
        float fb   = voices.at (vi).phs.at (kb + 3);
        float body = 0.0f;

        if (mode == 0)
        {
            body = float (sin (a2p + tone * 1.6f * fb));
            fb   = body;
        }
        else if (mode == 1)
        {
            float pw    = 0.0003f + 0.002f * chr;
            float pulse = t < pw ? 1.0f - t / pw : 0.0f;
            float gsat  = 1.0f + tone * 3.0f;
            body = float (tanh (float (sin (a2p)) * gsat)) / float (tanh (gsat)) + chr * 0.5f * pulse;
        }
        else if (mode == 2)
        {
            body = float (sin (a2p + tone * 1.0f * fb)) + chr * 0.3f * float (sin (2.0f * a2p)) * env;
            fb   = body;
            body *= 0.8f;
        }
        else
        {
            body = float (sin (a2p + tone * 2.0f * fb));
            fb   = body;
            body = clamp (body * (3.0f + 12.0f * chr), -1.0f, 1.0f);
        }

        voices.at (vi).phs.at (kb + 3) = fb;

        float amp  = env * (1.0f + kq (o, 12) * 3.0f * float (exp (-t / 0.006f)));
        float tail = clamp ((dec * 2.4f - t) / (dec * 0.4f), 0.0f, 1.0f);
        float y    = body * amp * tail * min (1.0f, t / 0.0005f);

        
        float sub = kq (o, 11);

        if (sub > 0.0f)
        {
            float sp = voices.at (vi).phs.at (kb + 2) + fend * 0.5f * dt;
            sp = sp - float (floor (sp));
            voices.at (vi).phs.at (kb + 2) = sp;
            y += float (sin (6.2831853f * sp)) * sub * float (pow (env, 0.7f)) * tail * min (1.0f, t / 0.0008f);
        }

        
        float nz = nextNoise();
        float cl = kq (o, 6);

        if (cl > 0.0f)
        {
            float hpS = voices.at (vi).phs.at (kb + 4);
            hpS += 0.08f * (nz - hpS);
            voices.at (vi).phs.at (kb + 4) = hpS;
            float ct  = kq (o, 7);
            float lg  = clamp (float (twoPi) * (800.0f + 15000.0f * ct * ct) * dt, 0.001f, 0.95f);
            float lpS = voices.at (vi).phs.at (kb + 5);
            lpS += lg * ((nz - hpS) - lpS);
            voices.at (vi).phs.at (kb + 5) = lpS;
            y += lpS * cl * 1.4f * float (exp (-t / (kq (o, 14) * 0.001f)));
        }

        
        float nl = kq (o, 8);

        if (nl > 0.0f)
        {
            float nS = voices.at (vi).phs.at (kb + 6);
            nS += 0.35f * (nz - nS);
            voices.at (vi).phs.at (kb + 6) = nS;
            y += (nz - nS) * nl * 0.5f * float (pow (env, 1.2f)) * tail;
        }

        
        float drv = kq (o, 9);

        if (drv > 0.001f)
        {
            int   dc = clamp (int (kq (o, 10) + 0.5f), 0, 5);
            float g  = 1.0f + drv * (mode == 3 ? 14.0f : 8.0f);
            float sh = kickShape (dc, y * g) / kickShape (dc, g);
            y = y + (sh - y) * clamp (drv * 3.0f, 0.0f, 1.0f);
        }

        voices.at (vi).phs.at (kb) = t + dt;

        return y * 0.7f;
    }
void srcInit()
{
    for (int io = 0; io < 6; ++io)
        {
            for (int ik = 0; ik < 64; ++ik)
                op.at (io * 64 + ik) = 0.0f;

            op.at (io * 64 + 1)  = 0.0f;
            op.at (io * 64 + 7)  = 1.0f;
            op.at (io * 64 + 49) = 1.0f;
            op.at (io * 64 + 50) = 8.0f;
            
            op.at (io * 64 + 56) = 0.0f;
            op.at (io * 64 + 57) = 0.0f;
            op.at (io * 64 + 58) = 1.0f;
            op.at (io * 64 + 59) = 0.5f;
            op.at (io * 64 + 60) = 0.3f;
            op.at (io * 64 + 61) = 0.0f;
            op.at (io * 64 + 62) = 0.0f;
            op.at (io * 64 + 63) = 0.5f;
            
            
            phyP.at (io * 32 + 0) = 0.25f;
            phyP.at (io * 32 + 1) = 0.6f;
            phyP.at (io * 32 + 2) = 60.0f;
            phyP.at (io * 32 + 3) = 0.0f;
            phyP.at (io * 32 + 4) = 2.5f;
            phyP.at (io * 32 + 5) = 0.5f;
            phyP.at (io * 32 + 6) = 0.3f;
            phyP.at (io * 32 + 7) = 0.0f;
            phyP.at (io * 32 + 8) = 3.0f;
            phyP.at (io * 32 + 9) = 1.5f;
            phyP.at (io * 32 + 10) = 0.5f;
            phyP.at (io * 32 + 11) = 0.3f;
            phyP.at (io * 32 + 12) = 0.0f;
            phyP.at (io * 32 + 13) = 12.0f;
            phyP.at (io * 32 + 14) = 0.35f;
            phyP.at (io * 32 + 15) = 0.0f;
            phyP.at (io * 32 + 16) = 0.8f;
            phyP.at (io * 32 + 17) = 0.0f;
            phyP.at (io * 32 + 18) = 0.5f;
            phyP.at (io * 32 + 19) = 0.0f;
            phyP.at (io * 32 + 20) = 1.5f;
            phyP.at (io * 32 + 21) = 0.5f;
            phyP.at (io * 32 + 22) = 0.0f;
            phyP.at (io * 32 + 23) = 1.0f;
            phyP.at (io * 32 + 24) = 0.2f;
            phyP.at (io * 32 + 25) = 0.3f;
            phyP.at (io * 32 + 26) = 0.0f;
            phyP.at (io * 32 + 27) = 0.0f;
            phyP.at (io * 32 + 28) = 0.0f;
            phyP.at (io * 32 + 29) = 0.0f;
            phyP.at (io * 32 + 30) = 0.0f;
            
            
            terP.at (io * 16 + 0) = 0.0f;
            terP.at (io * 16 + 1) = 0.0f;
            terP.at (io * 16 + 2) = 0.6f;
            terP.at (io * 16 + 3) = 0.6f;
            terP.at (io * 16 + 4) = 0.0f;
            terP.at (io * 16 + 5) = 1.0f;
            terP.at (io * 16 + 6) = 0.0f;
            terP.at (io * 16 + 7) = 0.0f;
            terP.at (io * 16 + 8) = 1.0f;
            terP.at (io * 16 + 9) = 0.0f;
            terP.at (io * 16 + 10) = 1.0f;
            terP.at (io * 16 + 11) = 0.0f;
            terP.at (io * 16 + 12) = 0.3f;
            terP.at (io * 16 + 13) = 0.0f;
            terP.at (io * 16 + 14) = 16.0f;
            terP.at (io * 16 + 15) = 0.0f;
            
            
            jpP.at (io * 16 + 0) = 6.0f;
            jpP.at (io * 16 + 1) = 0.5f;
            jpP.at (io * 16 + 2) = 0.0f;
            jpP.at (io * 16 + 3) = 1.0f;
            jpP.at (io * 16 + 4) = 0.4f;
            jpP.at (io * 16 + 5) = 0.7f;
            jpP.at (io * 16 + 6) = 0.7f;
            jpP.at (io * 16 + 7) = 0.5f;
            jpP.at (io * 16 + 8) = 0.3f;
            jpP.at (io * 16 + 9) = 0.5f;
            jpP.at (io * 16 + 10) = 0.2f;
            jpP.at (io * 16 + 11) = 0.5f;
            jpP.at (io * 16 + 12) = 0.3f;
            jpP.at (io * 16 + 13) = 0.0f;
            jpP.at (io * 16 + 14) = 0.0f;
            jpP.at (io * 16 + 15) = 0.0f;
            
            
            grP.at (io * 16 + 0) = 0.3f;
            grP.at (io * 16 + 1) = 0.5f;
            grP.at (io * 16 + 2) = 0.5f;
            grP.at (io * 16 + 3) = 0.1f;
            grP.at (io * 16 + 4) = 0.0f;
            grP.at (io * 16 + 5) = 0.5f;
            grP.at (io * 16 + 6) = 0.0f;
            grP.at (io * 16 + 7) = 0.0f;
            grP.at (io * 16 + 8) = 0.0f;
            grP.at (io * 16 + 9) = 0.3f;
            grP.at (io * 16 + 10) = 0.0f;
            grP.at (io * 16 + 11) = 0.0f;
            
            
            adP.at (io * 16 + 0) = 0.0f;
            adP.at (io * 16 + 1) = 3.0f;
            adP.at (io * 16 + 2) = 0.0f;
            adP.at (io * 16 + 3) = 32.0f;
            adP.at (io * 16 + 4) = 0.0f;
            adP.at (io * 16 + 5) = 0.0f;
            adP.at (io * 16 + 6) = 0.0f;
            adP.at (io * 16 + 7) = 0.4f;
            adP.at (io * 16 + 8) = 0.0f;
            adP.at (io * 16 + 9) = 0.0f;
            adP.at (io * 16 + 10) = 2.0f;
            adP.at (io * 16 + 11) = 0.0f;
            adP.at (io * 16 + 12) = 0.0f;
            adP.at (io * 16 + 13) = 0.3f;
            adP.at (io * 16 + 14) = 0.5f;
            
            
            kickP.at (io * 16 + 0) = 0.0f;
            kickP.at (io * 16 + 1) = 2.5f;
            kickP.at (io * 16 + 2) = 60.0f;
            kickP.at (io * 16 + 3) = 0.5f;
            kickP.at (io * 16 + 4) = 450.0f;
            kickP.at (io * 16 + 5) = 0.3f;
            kickP.at (io * 16 + 6) = 0.35f;
            kickP.at (io * 16 + 7) = 0.5f;
            kickP.at (io * 16 + 8) = 0.0f;
            kickP.at (io * 16 + 9) = 0.2f;
            kickP.at (io * 16 + 10) = 1.0f;
            kickP.at (io * 16 + 11) = 0.0f;
            kickP.at (io * 16 + 12) = 0.3f;
            kickP.at (io * 16 + 13) = 0.0f;
            kickP.at (io * 16 + 14) = 6.0f;
            kickP.at (io * 16 + 15) = 0.5f;
            
            
            spP.at (io * 16 + 0) = 0.0f;
            spP.at (io * 16 + 1) = 0.0f;
            spP.at (io * 16 + 2) = 0.5f;
            spP.at (io * 16 + 3) = 0.0f;
            spP.at (io * 16 + 4) = 0.0f;
            spP.at (io * 16 + 5) = 0.3f;
            spP.at (io * 16 + 6) = 0.0f;
            spP.at (io * 16 + 7) = 0.0f;
            spP.at (io * 16 + 8) = 1.0f;
            spP.at (io * 16 + 9) = 0.0f;
            spP.at (io * 16 + 10) = 0.0f;
            spP.at (io * 16 + 11) = 0.0f;
            spP.at (io * 16 + 12) = 0.0f;
            spP.at (io * 16 + 13) = 0.0f;
            spP.at (io * 16 + 14) = 0.5f;
            spP.at (io * 16 + 15) = 0.0f;
            
            
            sfP.at (io * 16 + 0) = 0.0f;
            sfP.at (io * 16 + 1) = 0.5f;
            sfP.at (io * 16 + 2) = 0.0f;
            sfP.at (io * 16 + 3) = 0.0f;
            sfP.at (io * 16 + 4) = 0.0f;
            sfP.at (io * 16 + 5) = 0.0f;
            sfP.at (io * 16 + 6) = 0.0f;
            sfP.at (io * 16 + 7) = 1.0f;
            sfP.at (io * 16 + 8) = 0.0f;
            sfP.at (io * 16 + 9) = 0.0f;
            
            
            bpP.at (io * 16 + 0) = 2.0f;
            bpP.at (io * 16 + 1) = 3.0f;
            bpP.at (io * 16 + 2) = 0.0f;
            bpP.at (io * 16 + 3) = 0.0f;
            bpP.at (io * 16 + 4) = 0.22f;
            bpP.at (io * 16 + 5) = 0.5f;
            bpP.at (io * 16 + 6) = 0.18f;
            bpP.at (io * 16 + 7) = 0.05f;
            bpP.at (io * 16 + 8) = 0.4f;
            bpP.at (io * 16 + 9) = 0.3f;
            bpP.at (io * 16 + 10) = 0.5f;
            bpP.at (io * 16 + 11) = 1.0f;
            bpP.at (io * 16 + 12) = 9.0f;
            bpP.at (io * 16 + 13) = 0.4f;
            bpP.at (io * 16 + 14) = 0.0f;
            bpP.at (io * 16 + 15) = 0.0f;
            
            
            smP.at (io * 16 + 0) = 1.0f;
            smP.at (io * 16 + 1) = 0.0f;
            smP.at (io * 16 + 2) = 1.0f;
            smP.at (io * 16 + 3) = 0.0f;
            smP.at (io * 16 + 4) = 0.0f;
            smP.at (io * 16 + 5) = 0.0f;
            smP.at (io * 16 + 6) = 1.0f;
            smP.at (io * 16 + 7) = 0.0f;
            smP.at (io * 16 + 8) = 0.0f;
            smP.at (io * 16 + 9) = 1.0f;
            smP.at (io * 16 + 10) = 1.0f;
            
            
            wtP.at (io * 16 + 0) = 0.0f;
            wtP.at (io * 16 + 1) = 0.5f;
            wtP.at (io * 16 + 2) = 0.0f;
            wtP.at (io * 16 + 3) = 1.0f;
            
            
            swP.at (io * 16 + 0) = 12.0f;
            swP.at (io * 16 + 1) = 0.7f;
            swP.at (io * 16 + 2) = 0.3f;
            swP.at (io * 16 + 3) = 0.25f;
            swP.at (io * 16 + 4) = 0.4f;
            swP.at (io * 16 + 5) = 0.5f;
            swP.at (io * 16 + 6) = 0.0f;
            swP.at (io * 16 + 7) = 0.0f;
            swP.at (io * 16 + 8) = 0.3f;
            swP.at (io * 16 + 9) = 0.6f;
            
            op.at (io * 64 + 11) = 3.0f;
            op.at (io * 64 + 12) = 60.0f;
            op.at (io * 64 + 13) = 1.0f;
            op.at (io * 64 + 14) = 0.25f;
            op.at (io * 64 + 15) = 1.0f;
            op.at (io * 64 + 16) = 0.75f;
            op.at (io * 64 + 19) = 0.5f;
            op.at (io * 64 + 21) = 0.5f;
            op.at (io * 64 + 24) = 0.0f;
            op.at (io * 64 + 25) = 0.5f;
            op.at (io * 64 + 26) = 0.0f;
            op.at (io * 64 + 27) = 0.0f;
            op.at (io * 64 + 30) = 1.0f;
            op.at (io * 64 + 32) = 8000.0f;
            op.at (io * 64 + 33) = 0.25f;
            op.at (io * 64 + 35) = 0.5f;
            op.at (io * 64 + 39) = 300.0f;
            op.at (io * 64 + 41) = 250.0f;
            op.at (io * 64 + 43) = 0.3f;
            op.at (io * 64 + 44) = 1.0f;
            updateWtUni (io);
        }
}
};
} // namespace njofx
