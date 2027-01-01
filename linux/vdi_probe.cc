// Test the same playback interface as audio_host, using the guest loader,
// libhilog, pthreads, libc and the unmodified VDI driver built by linux/drivers.
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "audio/audio_vdi/iaudio_manager_vdi.h"

int main() {
    auto lib=dlopen("/vendor/lib64/libaudio_primary_impl.z.so",RTLD_NOW);
    if (!lib) { fprintf(stderr,"VDI: %s\n",dlerror()); return 91; }
    auto create=(IAudioManagerVdi*(*)())dlsym(lib,"AudioManagerCreateIfInstance");
    auto destroy=(int(*)(IAudioManagerVdi*))dlsym(lib,"AudioManagerDestroyIfInstance");
    if (!create || !destroy) return 92;
    auto mgr=create();
    AudioAdapterDescriptorVdi desc{};
    uint32_t count=1;
    if (!mgr || mgr->GetAllAdapters(mgr,&desc,&count) || count!=1 ||
        !desc.adapterName || strcmp(desc.adapterName,"primary")) return 93;
    IAudioAdapterVdi *adapter=nullptr;
    if (mgr->LoadAdapter(mgr,&desc,&adapter) || !adapter || adapter->InitAllPorts(adapter)) return 94;
    IAudioRenderVdi *render=nullptr;
    AudioDeviceDescriptorVdi device{};
    AudioSampleAttributesVdi attrs{};
    attrs.type=AUDIO_VDI_IN_MEDIA;
    attrs.interleaved=true;
    attrs.format=AUDIO_VDI_FORMAT_TYPE_PCM_16_BIT;
    attrs.sampleRate=48000; attrs.channelCount=2; attrs.frameSize=4;
    attrs.isSignedData=true;
    if (adapter->CreateRender(adapter,&device,&attrs,&render) || !render) return 95;
    if (render->Start(render)) return 96;
    puts("waiting for playback");
    fflush(stdout);
    if (getchar()!='!') return 97;
    int16_t block[960*2];
    for (int i=0;i<960;i++) { block[2*i]=i; block[2*i+1]=-1-i; }
    uint64_t done=0;
    if (render->RenderFrame(render,(int8_t*)block,sizeof(block),&done) ||
        done!=sizeof(block) || render->DrainBuffer(render,nullptr)) return 98;
    AudioTimeStampVdi stamp{};
    uint64_t position=0;
    if (render->GetRenderPosition(render,&position,&stamp) || position!=960 ||
        render->Stop(render) || adapter->DestroyRender(adapter,render) ||
        mgr->UnloadAdapter(mgr,adapter) || destroy(mgr)) return 99;
    usleep(50000);
    return 0;
}
