/* Compile with: gcc -O2 -std=c99 -I../Core/Inc test_features_host.c ../Core/Src/svm_features.c -lm -o test_features_host */
#include "svm_features.h"
#include "svm_model.h"
#include <stdio.h>
#include <stdint.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    if (pwm_target_from_svm_class(0)!=75 || pwm_target_from_svm_class(1)!=30 || pwm_target_from_svm_class(2)!=50 || pwm_target_from_svm_class(-1)!=0) return 2;
    int8_t win[SVM_N_SAMPLES];
    float f[SVM_N_FEATURES];
    SVM_Features_Init();
    while (fread(win,1,sizeof(win),stdin)==sizeof(win)) {
        int error = SVM_Features_FromRawZ(win,f);
        if (error) { fprintf(stderr,"Feature error: %d\n",error); return 1; }
        int cls=svm_predict_from_features(f);
        printf("%d",cls);
        for (unsigned k=0;k<SVM_N_FEATURES;++k) printf(",%.9g",f[k]);
        putchar('\n');
    }
    return 0;
}
