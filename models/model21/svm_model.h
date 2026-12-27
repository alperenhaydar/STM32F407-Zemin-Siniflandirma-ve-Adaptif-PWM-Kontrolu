/* STM32F407 - exported LinearSVC model (source: train_svm.py).
 * Classifier is not sensor/FFT code: call after extracting all 7 matching features.
 * No claims about hardware testing or original data provenance.
 */
#ifndef LIS302DL_SVM_MODEL_H
#define LIS302DL_SVM_MODEL_H
#define SVM_FEATURE_COUNT 7
#define SVM_CLASS_COUNT 3
#define SVM_FS_HZ 400
#define SVM_WINDOW_LEN 400
#define SVM_HOP_LEN 200
/* Output enum order matches these class names. */
static const char* const svm_class_labels[3] = {"PARKE","PARKE_CAKIL","PARKE_KUM"};
static const float svm_feature_mean[7] = {1.558056623e-01f,2.592640877e+00f,1.504641771e-02f,9.226153605e-03f,9.628959000e-03f,2.831936777e-01f,1.002884284e-01f};
static const float svm_feature_scale[7] = {1.012640670e-01f,5.413515568e-01f,2.035802230e-02f,1.346825995e-02f,1.591438800e-02f,1.875683963e-01f,3.456700966e-02f};
static const float svm_weights[3][7] = {
  {-3.401422203e-01f,-1.694241762e-01f,-2.447689883e-03f,-1.393832117e-01f,-8.968826383e-02f,-1.210201383e+00f,-3.925179318e-02f},
  {8.662352562e-01f,-1.037735566e-01f,-1.186584830e+00f,7.421796918e-01f,-4.341781437e-01f,3.296649158e-01f,7.030831575e-01f},
  {-1.087636471e+00f,-7.116393000e-02f,1.762387514e+00f,-6.283286214e-01f,8.221547306e-02f,1.613736868e+00f,-6.053384542e-01f},
};
static const float svm_biases[3] = {-4.757439196e-01f,-1.745212674e+00f,1.865339279e-01f};
/* Returns class index in svm_class_labels, or -1 for nonfinite features.
 * Alternative optimization: precompute (w/sigma) and intercept offset. */
static inline int svm_predict_from_features(const float x[7]) {
    if (!x) return -1;
    float z[7];
    for (int k=0;k<7;k++) {
        /* Simple overflow or NaN rejection without libc dependencies. */
        if (!(x[k] == x[k]) || x[k] > 1e20f || x[k] < -1e20f) return -1;
        z[k] = (x[k]-svm_feature_mean[k])/svm_feature_scale[k];
    }
    float best = -3.402823466e38f; int idx=-1;
    for(int c=0;c<3;c++) {
        float score=svm_biases[c];
        for(int k=0;k<7;k++) score+=svm_weights[c][k]*z[k];
        if(score>best){best=score;idx=c;}
    }
    return idx;
}
static inline int pwm_target_from_svm_class(int cls) {
    if (cls<0 || cls>=3) return 0;  /* fault-safe stop */
    /* label order alphabetical: PARKE, PARKE_CAKIL, PARKE_KUM */
    switch(cls) {
        case 0: return 75;
        case 1: return 30;
        case 2: return 50;
        default: return 0;
    }
}
#endif
