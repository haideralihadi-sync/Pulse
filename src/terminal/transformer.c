/* CPU decoding of the row-quantized Pulse 4 checkpoint. One process, one KV cache. */
#include "v4.h"
#include <math.h>
#include <assert.h>
#if defined(__APPLE__) && !defined(PULSE_SCALAR)
#define ACCELERATE_NEW_LAPACK
#include <Accelerate/Accelerate.h>
#define PULSE_BLAS
#elif defined(PULSE_BLAS)
#include <cblas.h>
#endif

enum { D=V4_D, M=V4_M, H=V4_H, K=D/H, T=V4_T };
typedef struct {
    float norm1[D],qkv[3*D][D],att[D][D],norm2[D],gate[2*M][D],down[D][M];
} layer;
typedef struct {
    float embed[V4_V][D];
    layer blocks[V4_L];
    float norm[D],bridge[V4_L-1][D];
    int residuals;
    float cosines[T][K/2],sines[T][K/2];
    float key[V4_L][T][D],value[V4_L][T][D];
    float x[T][D],normed[T][D],qkv[T][3*D],hidden[T][2*M],swish[T][M],context[T][D];
} decoder;
static decoder *net;

/* The build verifier checks matrix lengths, endianness and all scales. */
static const unsigned char *matrix(const unsigned char *p,float *out,int rows,int cols) {
    const unsigned char *q=p+4*rows;
    for (int r=0;r<rows;r++) {
        float scale;
        memcpy(&scale,p+4*r,4);
        for (int j=0;j<cols;j++) *out++=scale*(int8_t)*q++;
    }
    return q;
}

static void load(void) {
    if (net) return;
    net=malloc(sizeof *net);
    if (!net) {fputs("Insufficient RAM. Try pulse --compact.\n",stderr);exit(1);}
    const unsigned char *p=matrix(pulse_weights+28,&net->embed[0][0],V4_V,D);
    for (int l=0;l<V4_L;l++) {
        layer *w=net->blocks+l;
        memcpy(w->norm1,p,4*D);p+=4*D;
        p=matrix(p,w->qkv[0],3*D,D);
        p=matrix(p,w->att[0],D,D);
        memcpy(w->norm2,p,4*D);p+=4*D;
        p=matrix(p,w->gate[0],2*M,D);
        p=matrix(p,w->down[0],D,M);
    }
    memcpy(net->norm,p,4*D);
    net->residuals=!memcmp(pulse_weights,"PVR4",4);
    if (net->residuals) memcpy(net->bridge,p+4*D,sizeof net->bridge);
    for (int t=0;t<T;t++) for (int j=0;j<K/2;j++) {
        float angle=t*powf(10000.f,-2.f*j/K);
        net->cosines[t][j]=cosf(angle);
        net->sines[t][j]=sinf(angle);
    }
}

static void linear(float *out,const float *x,const float *w,int n,int in,int rows,int residual) {
#ifdef PULSE_BLAS
    if (n==1)
        cblas_sgemv(CblasRowMajor,CblasNoTrans,rows,in,1,w,in,x,1,(float)residual,out,1);
    else
        cblas_sgemm(CblasRowMajor,CblasNoTrans,CblasTrans,n,rows,in,1,x,in,w,in,(float)residual,out,rows);
#else
    /* C99 fallback with independent accumulators. All widths are multiples of eight. */
    for (int r=0;r<rows;r++) for (int i=0;i<n;i++) {
        float sums[8]={0};
        const float *a=x+i*in,*b=w+r*in;
        for (int j=0;j<in;j+=8) for (int k=0;k<8;k++) sums[k]+=a[j+k]*b[j+k];
        float sum=residual?out[i*rows+r]:0.f;
        for (int k=0;k<8;k++) sum+=sums[k];
        out[i*rows+r]=sum;
    }
#endif
}

static void norm(const float *w,int count) {
    for (int i=0;i<count;i++) {
        float total=0;
        const float *x=net->x[i];
        for (int j=0;j<D;j++) total+=x[j]*x[j];
        float r=1.f/sqrtf(total/D+1.e-5f);
        for (int j=0;j<D;j++) net->normed[i][j]=x[j]*r*w[j];
    }
}

static void rotate(float *x,int pos) {
    for (int i=0;i<D;i+=2) {
        int j=(i%K)/2;
        float a=x[i],b=x[i+1],c=net->cosines[pos][j],s=net->sines[pos][j];
        x[i]=a*c-b*s;
        x[i+1]=a*s+b*c;
    }
}

static void attend(int l,int i,int pos) {
    float *q=net->qkv[i],*k=net->key[l][pos];
    memcpy(k,q+D,D*sizeof(float));
    memcpy(net->value[l][pos],q+2*D,D*sizeof(float));
    /* Reuse layer one's value at this same token, in both prefill and cached decoding. */
    if (l && net->residuals) {
        for (int j=0;j<D;j++)
            net->value[l][pos][j]+=net->bridge[l-1][j]*net->value[0][pos][j];
    }
    rotate(q,pos);rotate(k,pos);
    for (int offset=0;offset<D;offset+=K) {
        float scores[T],max=-INFINITY,total=0;
        for (int t=0;t<=pos;t++) {
            const float *key=net->key[l][t]+offset;
            float dot=0;
            for (int j=0;j<K;j++) dot+=q[offset+j]*key[j];
            scores[t]=dot*.125f;
            if (scores[t]>max) max=scores[t];
        }
        for (int t=0;t<=pos;t++) total+=(scores[t]=expf(scores[t]-max));
        float *dst=net->context[i]+offset;
        memset(dst,0,K*sizeof *dst);
        for (int t=0;t<=pos;t++) {
            float a=scores[t]/total;
            const float *v=net->value[l][t]+offset;
            for (int j=0;j<K;j++) dst[j]+=a*v[j];
        }
    }
}

const float *v4_forward(const token *ids,int position,int count) {
    load();
    assert(position>=0&&count>0&&position+count<=T);
    for (int i=0;i<count;i++) {
        assert(ids[i]<V4_V);
        memcpy(net->x[i],net->embed[ids[i]],D*sizeof(float));
    }
    for (int l=0;l<V4_L;l++) {
        layer *w=net->blocks+l;
        norm(w->norm1,count);
        linear(net->qkv[0],net->normed[0],w->qkv[0],count,D,3*D,0);
        for (int i=0;i<count;i++) attend(l,i,position+i);
        linear(net->x[0],net->context[0],w->att[0],count,D,D,1);
        norm(w->norm2,count);
        linear(net->hidden[0],net->normed[0],w->gate[0],count,D,2*M,0);
        for (int i=0;i<count;i++) for (int j=0;j<M;j++) {
            float g=net->hidden[i][j];
            net->swish[i][j]=g*net->hidden[i][M+j]/(1.f+expf(-g));
        }
        linear(net->x[0],net->swish[0],w->down[0],count,M,D,1);
    }
    norm(net->norm,count);
    return net->normed[0];
}

void v4_output(const float *h,float *logits,int count) {
    linear(logits,h,net->embed[0],count,D,V4_V,0);
}
