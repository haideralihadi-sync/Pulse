#include "pulse.h"
#include "route.h"
#include <math.h>
#include <sys/stat.h>
#ifdef __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#endif

static const char *const kinds[]={"","image","audio","text","code","bytes","bits","series"};

static int route(const uint8_t *b,size_t n) {
    const char *const names[]={"prose","Python","JavaScript","C","JSON","markup"};
    unsigned ids[129],nt=0;
    size_t size=sizeof vocabulary/sizeof vocabulary[0];
    if (n>4096) n=4096;
    for (size_t i=0;i<n && nt<128;) {
        if (isspace(b[i])) {i++;continue;}
        size_t from=i++;
        int word=isalpha(b[from])||b[from]=='_'||b[from]>=128,number=isdigit(b[from]);
        if (word) {
            while (i<n && (isalnum(b[i])||b[i]=='_'||b[i]>=128)) i++;
        } else if (number) {
            while (i<n && isdigit(b[i])) i++;
        } else if (i<n && ((b[from]=='=' && (b[i]=='='||b[i]=='>'))||(b[from]=='!'&&b[i]=='='))) i++;
        unsigned j=0;
        for (;j<size;j++) if (strlen(vocabulary[j])==i-from && !memcmp(b+from,vocabulary[j],i-from)) break;
        ids[nt++]=j<size?j:(unsigned)size+(number?0:word?1:2);
    }
    ids[nt++]=(unsigned)size+3;
    double scores[6]={0};
    for (unsigned h=0;h<3;h++) {
        double sum=0,v[6]={0};
        for (unsigned i=0;i<nt;i++) {
            const unsigned char *w=weights+(ids[i]*3+h)*7;
            double a=exp((int8_t)w[0]/32.0);
            sum+=a;
            for (int j=0;j<6;j++) v[j]+=a*(int8_t)w[j+1]/32.0;
        }
        for (int j=0;j<6;j++) scores[j]+=v[j]/sum;
    }
    double total=0;
    int best=0;
    for (int j=0;j<6;j++) {total+=exp(scores[j]);if (scores[j]>scores[best]) best=j;}
    double prob=exp(scores[best])/total;
    printf("Format estimate · %s\n",prob<.70?"uncertain":names[best]);
    return prob>=.70&&best?PS_CODE:PS_TEXT;
}

static unsigned u16(const uint8_t *b) {return b[0]+256u*b[1];}
static uint32_t u32(const uint8_t *b) {return u16(b)+65536u*u16(b+2);}
static size_t sound(const uint8_t *b,size_t n,uint8_t *pcm) {
    size_t channels=0,width=0,rate=0;
    if (n<44 || u32(b+4)>n-8) return 0;
    n=(size_t)u32(b+4)+8;
    for (size_t i=12;i+8<=n;) {
        size_t len=u32(b+i+4);
        if (len>n-i-8) return 0;
        const uint8_t *p=b+i+8;
        if (!memcmp(b+i,"fmt ",4)) {
            if (len<16||u16(p)!=1) return 0;
            channels=u16(p+2);width=u16(p+14);rate=u32(p+4);
            if ((channels!=1&&channels!=2)||(width!=8&&width!=16)||rate<8000||rate>96000) return 0;
            width/=8;
            if (u16(p+12)!=channels*width) return 0;
        } else if (channels && !memcmp(b+i,"data",4)) {
            if (len%(channels*width)) return 0;
            size_t frames=len/(channels*width);
            size_t count=(size_t)((uint64_t)frames*8000/rate);
            if (count>16000) count=16000;
            for (size_t t=0;t<count;t++) {
                size_t start=t*rate/8000*channels,end=(t+1)*rate/8000*channels;
                unsigned sum=0;
                for (size_t j=start;j<end;j++) sum+=width==1?p[j]:(p[2*j+1]^128);
                pcm[t]=(uint8_t)(sum/(end-start));
            }
            printf("PCM · %zu Hz · %.2f seconds examined\n",rate,count/8000.);
            return count;
        }
        i+=len+8+(len&1);
    }
    return 0;
}

static int picture(const uint8_t *p,size_t n,uint8_t *out) {
#ifdef __APPLE__
    CFDataRef bytes=CFDataCreate(NULL,p,(CFIndex)n);
    if (!bytes) return 0;
    CGImageSourceRef src=CGImageSourceCreateWithData(bytes,NULL);
    CFRelease(bytes);
    if (!src) return 0;
    int size=8,ok=0;
    CFNumberRef dim=CFNumberCreate(NULL,kCFNumberIntType,&size);
    const void *keys[]={kCGImageSourceThumbnailMaxPixelSize,kCGImageSourceCreateThumbnailFromImageAlways,kCGImageSourceCreateThumbnailWithTransform};
    const void *values[]={dim,kCFBooleanTrue,kCFBooleanTrue};
    CFDictionaryRef opts=CFDictionaryCreate(NULL,keys,values,3,NULL,NULL);
    CGImageRef image=CGImageSourceCreateThumbnailAtIndex(src,0,opts);
    CFRelease(src);CFRelease(opts);CFRelease(dim);
    if (!image) return 0;
    uint8_t pixels[256]={0};
    CGColorSpaceRef color=CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx=CGBitmapContextCreate(pixels,8,8,8,32,color,kCGImageAlphaNoneSkipLast|kCGBitmapByteOrder32Big);
    if (ctx) {
        CGContextSetRGBFillColor(ctx,1,1,1,1);CGContextFillRect(ctx,CGRectMake(0,0,8,8));
        CGContextDrawImage(ctx,CGRectMake(0,0,8,8),image);
        for (int i=0;i<64;i++) memcpy(out+3*i,pixels+4*i,3);
        CGContextRelease(ctx);ok=1;
    }
    CGColorSpaceRelease(color);CGImageRelease(image);return ok;
#else
    (void)p;(void)n;(void)out;
    return 0;
#endif
}
static int label(pulse *p,int kind,ps_vector *x,const char *name) {
    ps_slot bank[PS_MAX_SLOTS]={0};
    char names[PS_MAX_SLOTS][TOPIC]={{0}};
    sqlite3_stmt *q=query(p->db,"SELECT kind,name,model FROM label ORDER BY rowid LIMIT 32",NULL,NULL,NULL);
    unsigned n=0,j=PS_MAX_SLOTS;
    while (step(q)==SQLITE_ROW) {
        if (sqlite3_column_bytes(q,2)!=(int)sizeof(ps_slot)) {finish(q);puts("Invalid saved label.");return 1;}
        memcpy(bank+n,sqlite3_column_blob(q,2),sizeof(ps_slot));
        bank[n].label=(uint8_t)(n+1);
        snprintf(names[n],TOPIC,"%s",sqlite3_column_text(q,1));
        if (name && !strcmp(names[n],name) && sqlite3_column_int(q,0)==kind) j=n;
        n++;
    }
    finish(q);
    if (name) {
        if (j==PS_MAX_SLOTS) j=n;
        if (j>=PS_MAX_SLOTS || !ps_update(bank,PS_MAX_SLOTS,kind,j+1,x)) {
            puts("Label bank full. Use /labels and /unlabel ID.");return 1;
        }
        q=query(p->db,"INSERT INTO label(kind,name,model) VALUES(?1,?2,?3) ON CONFLICT(kind,name) DO UPDATE SET model=excluded.model",NULL,NULL,NULL);
        sqlite3_bind_int(q,1,kind);sqlite3_bind_text(q,2,name,-1,SQLITE_TRANSIENT);
        sqlite3_bind_blob(q,3,bank+j,sizeof(ps_slot),SQLITE_TRANSIENT);
        finish(q);
        printf("Learned %s · %s · %u examples\n",name,kinds[kind],bank[j].count);
    } else {
        ps_result r=ps_match(bank,n,kind,x);
        printf("%s · ",kinds[kind]);
        if (r.label) printf("Closest label %s · distance %d/100\n",names[r.label-1],r.distance);
        else puts(r.distance==101?"No examples in this format.":"Uncertain match.");
    }
    return 1;
}
static int series(char *s,uint8_t *out) {
    double a[128],min=1e20,max=-1e20;
    int n=0;
    while (*s) {
        if (isspace((unsigned char)*s)||*s==',') {s++;continue;}
        char *end;
        double v=strtod(s,&end);
        if (s==end || !isfinite(v)||fabs(v)>1e12||n>=128||(*end&&*end!=','&&!isspace((unsigned char)*end))) return 0;
        a[n++]=v;min=fmin(min,v);max=fmax(max,v);s=end;
    }
    if (n<2) return 0;
    int linear=n>2,ratio=n>2&&a[0]!=0,fib=n>=5,quad=n>=4;
    double d=a[1]-a[0],r=a[0]?a[1]/a[0]:0,dd=n>=3?a[2]-2*a[1]+a[0]:0;
    for (int i=0;i<n;i++) {
        out[i]=(uint8_t)(max==min?128:round(255*((a[i]-min)/(max-min))));
        double tolerance=fmax(1.,fabs(a[i]))*1e-10;
        if (i>0 && fabs(a[i]-a[i-1]-d)>tolerance) linear=0;
        if (i>0 && fabs(a[i]-a[i-1]*r)>tolerance) ratio=0;
        if (i>1 && fabs(a[i]-a[i-1]-a[i-2])>tolerance) fib=0;
        if (i>1 && fabs(a[i]-2*a[i-1]+a[i-2]-dd)>tolerance) quad=0;
    }
    const char *rule=linear?"constant difference":ratio?"constant ratio":fib?"previous two values":quad?"second difference":NULL;
    double next=linear?a[n-1]+d:ratio?a[n-1]*r:fib?a[n-1]+a[n-2]:2*a[n-1]-a[n-2]+dd;
    for (int period=1;period<=n/2;period++) {
        int i=period;
        while (i<n&&a[i]==a[i-period]) i++;
        if (i==n) {rule="repeated cycle";next=a[n%period];break;}
    }
    if (rule&&isfinite(next)) printf("Possible next value %.12g · %s\n",next,rule);
    else puts("No simple rule supported.");
    return n;
}
int inspect(pulse *p,char *s) {
    if (!strcmp(s,"/device")) {device();return 1;}
    if (!strcmp(s,"/labels")) {
        sqlite3_stmt *q=query(p->db,"SELECT rowid,kind,name FROM label ORDER BY rowid",NULL,NULL,NULL);
        while (step(q)==SQLITE_ROW) {
            int k=sqlite3_column_int(q,1);
            if (k>0&&k<=7) printf("#%lld  %s · %s\n",sqlite3_column_int64(q,0),kinds[k],sqlite3_column_text(q,2));
        }
        finish(q);return 1;
    }
    if (!strncmp(s,"/unlabel ",9)) {
        finish(query(p->db,"DELETE FROM label WHERE rowid=?",s+9,NULL,NULL));
        puts(sqlite3_changes(p->db)?"Label removed.":"Unknown label.");return 1;
    }
    char *name=NULL;
    if (!strncmp(s,"/teach ",7)) {
        name=trim(s+7);s=strchr(name,' ');
        if (!s || s-name>=TOPIC) {puts("Use /teach LABEL /inspect FILE or /teach LABEL /bits 0101");return 1;}
        *s++=0;s=trim(s);
    }
    int kind=0;
    if (!strncmp(s,"/series ",8)) {kind=PS_SERIES;s+=8;}
    else if (!strncasecmp(s,"what comes next ",16)) {kind=PS_SERIES;s+=16;size_t l=strlen(s);if (l&&s[l-1]=='?') s[l-1]=0;}
    else if (!strncmp(s,"/bits ",6)) {kind=PS_BITS;s+=6;}
    else if (!strncmp(s,"/code ",6)) {kind=PS_CODE;s+=6;}
    else if (!strncmp(s,"/text ",6)) {kind=PS_TEXT;s+=6;}
    else if (!strncmp(s,"/inspect ",9)) s+=9;
    else if (!strncmp(s,"/bytes ",7)) {kind=PS_BYTES;s+=7;}
    else if (!strncmp(s,"/rgb ",5)) {kind=PS_RGB;s+=5;}
    else {if (name) puts("Choose an inspection command after the label.");return name!=NULL;}
    uint8_t input[PS_MAX_INPUT];
    size_t n=0;
    if (kind==PS_SERIES) n=(size_t)series(s,input);
    else if (kind==PS_BITS) {
        for (;*s;s++) {
            if (isspace((unsigned char)*s)||*s==',') continue;
            if (*s!='0'&&*s!='1') {n=0;break;}
            input[n++]=(uint8_t)(*s-'0');
        }
        for (size_t t=1;t<=n/2;t++) {
            size_t i=t;
            while (i<n&&input[i]==input[i-t]) i++;
            if (i==n) {printf("Possible next bit %u · period %zu\n",input[n%t],t);break;}
        }
    } else if (kind==PS_TEXT||kind==PS_CODE) {
        n=strlen(s);memcpy(input,s,n);route(input,n);
    } else {
        s=trim(s);
        struct stat st;
        if (stat(s,&st)||!S_ISREG(st.st_mode)||st.st_size<1||st.st_size>4194304) {
            puts("Choose a local regular file of 1 byte to 4 MiB.");return 1;
        }
        size_t len=(size_t)st.st_size;
        FILE *f=fopen(s,"rb");
        uint8_t *data=malloc(len);
        if (!data||!f||fread(data,1,len,f)!=len) {
            if (f) fclose(f);
            free(data);puts("Cannot read sample.");return 1;
        }
        fclose(f);
        if (!kind&&len>=12&&!memcmp(data,"RIFF",4)&&!memcmp(data+8,"WAVE",4)) {
            kind=PS_SOUND;n=sound(data,len,input);
        } else if (!kind && len>=8 && ((!memcmp(data,"\x89PNG\r\n\x1a\n",8))||(data[0]==255&&data[1]==216))) {
            kind=PS_RGB;
            if (picture(data,len,input)) n=192;
            else puts("Image decoder unavailable or invalid image. Use /rgb with an 8 × 8 RGB file.");
        } else {
            n=len>sizeof input?sizeof input:len;
            memcpy(input,data,n);
            if (len>n) puts("Inspecting the first 16 KiB.");
            if (!kind) {
                for (size_t i=0;i<n;i++) if (input[i]<9||(input[i]>13&&input[i]<32)) {kind=PS_BYTES;break;}
                if (!kind) kind=route(input,n);
            }
            if (kind==PS_BYTES) {
                unsigned bins[256]={0};double h=0;
                for (size_t i=0;i<n;i++) bins[input[i]]++;
                for (int j=0;j<256;j++) if (bins[j]) {double a=(double)bins[j]/n;h-=a*log2(a);}
                printf("%zu bytes · entropy %.2f bits per byte\n",n,h);
            }
        }
        free(data);
    }
    ps_vector x;
    if (!ps_encode(kind,input,n,&x)) {puts("Invalid sample for this format.");return 1;}
    return label(p,kind,&x,name);
}
