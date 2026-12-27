/* 256-point radix-2 FFT + identical feature definitions to train_svm.py.
 * Portable C99; compile with -lm (normally included by CubeIDE toolchain).
 * Float32 arithmetic yields small numeric differences versus scipy float64.
 */
#include "svm_features.h"
#include <math.h>
#include <stddef.h>
#include <float.h>

#define FFT_N 256U
#define FFT_HALF 128U
#define PSD_BINS 129U
#define FS 400.0f
#define PI_F 3.14159265358979323846f
#define SENSITIVITY_G_PER_LSB 0.072f

static float hann_window[FFT_N];
static float tw_re[FFT_HALF];
static float tw_im[FFT_HALF];
static float hann_energy;
/* Single main-loop inference path: static scratch avoids multi-kB stack use.
 * Never call this feature function concurrently from IRQ and main. */
static float samples[SVM_N_SAMPLES];
static float psd[PSD_BINS];
static float re[FFT_N], im[FFT_N];
static uint8_t initialized;

void SVM_Features_Init(void)
{
    hann_energy = 0.0f;
    for (unsigned i=0; i<FFT_N; ++i) {
        float t = (2.0f * PI_F * (float)i) / (float)FFT_N;
        hann_window[i] = 0.5f - 0.5f * cosf(t);
        hann_energy += hann_window[i] * hann_window[i];
    }
    for (unsigned k=0; k<FFT_HALF; ++k) {
        float a = (2.0f * PI_F * (float)k) / (float)FFT_N;
        tw_re[k] = cosf(a);
        tw_im[k] = -sinf(a);
    }
    initialized = 1;
}

/* Forward FFT with no normalization, matching scipy FFT convention. */
static void fft_256(float re[FFT_N], float im[FFT_N])
{
    unsigned j=0U;
    for (unsigned i=1; i<FFT_N; ++i) {
        unsigned bit=FFT_N >> 1U;
        while (j & bit) { j ^= bit; bit >>= 1U; }
        j ^= bit;
        if (i<j) {
            float tmp=re[i]; re[i]=re[j]; re[j]=tmp;
            tmp=im[i]; im[i]=im[j]; im[j]=tmp;
        }
    }
    for (unsigned size=2U; size<=FFT_N; size <<=1U) {
        unsigned half=size>>1U;
        unsigned step=FFT_N/size;
        for (unsigned base=0U; base<FFT_N; base+=size) {
            for (unsigned k=0U; k<half; ++k) {
                unsigned u=base+k, v=u+half;
                unsigned wi=k*step;
                float tr=tw_re[wi]*re[v]-tw_im[wi]*im[v];
                float ti=tw_re[wi]*im[v]+tw_im[wi]*re[v];
                float ur=re[u], ui=im[u];
                re[u]=ur+tr; im[u]=ui+ti;
                re[v]=ur-tr; im[v]=ui-ti;
            }
        }
    }
}

int SVM_Features_FromRawZ(const int8_t raw_z[SVM_N_SAMPLES], float features[SVM_N_FEATURES])
{
    if (!raw_z || !features || !initialized || hann_energy<=0.0f) return -1;

    float mean=0.0f;
    for (unsigned i=0; i<SVM_N_SAMPLES; ++i) {
        samples[i]=(float)raw_z[i]*SENSITIVITY_G_PER_LSB;
        mean += samples[i];
    }
    mean /= (float)SVM_N_SAMPLES;

    float m2=0.0f, m4=0.0f;
    for (unsigned i=0; i<SVM_N_SAMPLES; ++i) {
        float x=samples[i]-mean;
        float x2=x*x;
        m2 += x2;
        m4 += x2*x2;
    }
    m2 /= (float)SVM_N_SAMPLES;
    m4 /= (float)SVM_N_SAMPLES;
    features[0]=sqrtf(m2);
    features[1]=m4/(m2*m2+1.0e-20f);

    /* Welch PSD: 256-point periodic Hann, 128-point overlap, segments at 0, 128.
     * scipy.signal.welch detrend='constant': mean is removed per segment.
     */
    for (unsigned k=0;k<PSD_BINS;++k) psd[k]=0.0f;
    for (unsigned seg=0; seg<2U; ++seg) {
        unsigned start=seg*128U;
        float seg_mean=0.0f;
        for (unsigned n=0; n<FFT_N; ++n) seg_mean+=samples[start+n];
        seg_mean /= (float)FFT_N;
        for (unsigned n=0; n<FFT_N; ++n) {
            re[n]=(samples[start+n]-seg_mean)*hann_window[n];
            im[n]=0.0f;
        }
        fft_256(re,im);
        for (unsigned k=0; k<PSD_BINS; ++k) {
            float pow=re[k]*re[k]+im[k]*im[k];
            float gain=(k>0U && k<FFT_HALF)?2.0f:1.0f;
            psd[k] += 0.5f * gain * pow / (FS*hann_energy);
        }
    }

    float b1=0.0f,b2=0.0f,b3=0.0f;
    float sum_log=0.0f,sum_psd=0.0f;
    unsigned count=0U;
    const float delta_f=FS/(float)FFT_N;
    for (unsigned k=0; k<PSD_BINS; ++k) {
        float f=(float)k*delta_f;
        float band_power=psd[k]*delta_f;
        if (f>=5.0f && f<25.0f) b1+=band_power;
        if (f>=25.0f && f<70.0f) b2+=band_power;
        if (f>=70.0f && f<150.0f) b3+=band_power;
        if (f>=5.0f && f<150.0f) {
            float p=psd[k]+1.0e-12f;
            sum_log += logf(p);
            sum_psd += p;
            ++count;
        }
    }
    if (!count || sum_psd<=0.0f) return -2;
    features[2]=b1;
    features[3]=b2;
    features[4]=b3;
    features[5]=b3/(b1+b2+1.0e-10f);
    features[6]=expf(sum_log/(float)count)/(sum_psd/(float)count);
    for (unsigned i=0; i<SVM_N_FEATURES; ++i) {
        if (!isfinite(features[i])) return -3;
    }
    return 0;
}
