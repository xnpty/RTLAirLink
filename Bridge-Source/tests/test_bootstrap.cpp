/* Real bootstrap/journal/service sources, mocked kernel APIs. ioContext rejects
 * every registry/loop side effect before module return or under the API lock. */
#include "common.hpp"
#include "OwlyReadiness.hpp"
#include "OwlyStatus.hpp"
#include "OwlyFileBlocks.h"
#include "OwlyRuntime.hpp"
#include "ReleaseVersion.hpp"
#include <algorithm>
#include <iostream>
#include <thread>
#include "../src/Service.cpp"

uint32_t fakeStage=4;
bool fakeStagePresent=true;
bool fakeOptIn=true,fakeResource=true,apiHeld=false,moduleReturned=false;
bool fakeParent=true,fakeLoop=true,fakeTimer=true,fakeAdd=true,fakeArm=true,fakeRuntime=true;
int requested=0,loaded=0,released=0,started=0,registryCalls=0,resourceCalls=0;
int loopsMade=0,timersMade=0,liveLoops=0,liveTimers=0,runtimeCalls=0,deactivateCalls=0;
int addCalls=0,removeCalls=0,cancelCalls=0,registerCalls=0;
bool RTLAirBridge_startSuccess=false,RTLAirBridge_debugEnabled=false;
uint32_t RTLAirBridge_debugPrintDelay=0;
LiluAPI lilu;IOService root;IOTimerEventSource *lastTimer=nullptr;
IOWorkLoop *retainedRuntimeLoop=nullptr;
bool checkKernelArgument(const char *a) { return std::strcmp(a,"-owlyeb1off")==0 ? !fakeOptIn : false; }
void lilu_get_boot_args(const char *key,uint32_t *value,size_t) { if(fakeStagePresent&&std::strcmp(key,"owlyebstage")==0)*value=fakeStage; }
IOService *IOService::getResourceService() { ioContext();resourceCalls++;return fakeResource?&root:nullptr; }
static void startPluginModel() { assert(apiHeld && !moduleReturned);started++; }
PluginConfiguration RTLAirBridge_config {"RTLAirBridge",12,1,nullptr,0,nullptr,0,nullptr,0,KernelVersion::Target,KernelVersion::Target,startPluginModel};
extern "C" int RTLAirBridge_kern_start(kmod_info_t *,void *);
extern "C" int RTLAirBridge_kern_stop(kmod_info_t *,void *);
bool OwlyRuntime::initialize(IOWorkLoop *loop) {
 ioContext();runtimeCalls++;assert(loop);
 if(!fakeRuntime)return false;
 assert(!retainedRuntimeLoop);loop->retain();retainedRuntimeLoop=loop;return true;
}
void OwlyRuntime::deactivate() { ioContext();deactivateCalls++; }
static void reset() {
 if(retainedRuntimeLoop){retainedRuntimeLoop->release();retainedRuntimeLoop=nullptr;}
 assert(liveLoops==0&&liveTimers==0);
 fakeStage=4;fakeStagePresent=true;
 fakeOptIn=fakeResource=fakeParent=fakeLoop=fakeTimer=fakeAdd=fakeArm=fakeRuntime=true;
 apiHeld=moduleReturned=false;
 requested=loaded=released=started=registryCalls=resourceCalls=0;
 loopsMade=timersMade=runtimeCalls=deactivateCalls=0;
 addCalls=removeCalls=cancelCalls=registerCalls=0;
 RTLAirBridge_startSuccess=false;lilu=LiluAPI{};root.clear();
}
static void enter() {
 assert(RTLAirBridge_kern_start(nullptr,nullptr)==KERN_SUCCESS);
 assert(!apiHeld);
 assert(!registryCalls&&!resourceCalls&&!loopsMade&&!timersMade&&!runtimeCalls);
 moduleReturned=true;
}
static void cleanup(RTLAirBridge &s) { s.stop(&root);s.free(); }
static void testFileBlocks() {
 int one=1, all=15, zero=0, partial=3, invalid=-1;
 assert(owly_valid_code_page(&one,&zero,&zero));
 assert(owly_valid_code_page(&all,&zero,&zero));
 for(const int *bad : {&zero,&partial,&invalid,static_cast<int *>(nullptr)})
  assert(!owly_valid_code_page(bad,&zero,&zero));
 assert(!owly_valid_code_page(&one,&one,&zero));
 assert(!owly_valid_code_page(&all,&zero,&one));
 assert(!owly_valid_code_page(&all,nullptr,&zero));
 assert(!owly_valid_code_page(&all,&zero,nullptr));

 owly_file_blocks local {};
 for(unsigned n=0;n<OWLY_MAX_FILE_BLOCKS;n++)
  owly_note_block(&local,OWLY_FILE_BLUETOOTHD,n*OWLY_FILE_BLOCK_BYTES);
 owly_note_block(&local,OWLY_FILE_BLUETOOTHD,0x1000);
 assert(!local.overflow);
 owly_note_block(&local,OWLY_FILE_WIFIP2PD,0);
 assert(local.overflow && local.entries[0]==OWLY_FILE_BLUETOOTHD);
 local={};owly_note_block(&local,0,0);assert(local.overflow&&!local.entries[0]);
 local={};owly_note_block(&local,1,0x100000000ULL);assert(local.overflow&&!local.entries[0]);
 local={};owly_note_block(&local,1,0xaa4100);assert(local.overflow&&!local.entries[0]);

 const int before=registryCalls;
 std::thread writers[8];
 for(unsigned n=0;n<8;n++)writers[n]=std::thread([n]{
  for(unsigned i=0;i<1000;i++){
   OwlyStatus::fileBlock(OWLY_FILE_BLUETOOTHD,n&1?0xaa6000:0xaa7000);
   OwlyStatus::fileBlock(OWLY_FILE_BLUETOOTHD,n&1?0x410000:0x413000);
   OwlyStatus::fileBlock(OWLY_FILE_WIFIP2PD,0x410000);
  }
 });
 for(auto &w:writers)w.join();
 assert(registryCalls==before);
 OwlyStatus::flush(&root);
 const auto &data=root.strings.at(OWLY_FILE_BLOCKS_KEY);
 static_assert(sizeof(local)==68,"IORegistry file block ABI");
 assert(data.size()==sizeof(local));std::memcpy(&local,data.data(),sizeof(local));
 assert(!local.overflow);
 std::sort(local.entries,local.entries+OWLY_MAX_FILE_BLOCKS);
 assert(!local.entries[12] && local.entries[13]==0x410001 &&
        local.entries[14]==0x410002 && local.entries[15]==0xaa4001);
 std::cout<<"PASS validator results, file offsets, coalescing, concurrent journal and bounds\n";
}
int main() {
 reset();enter();assert(requested==1&&loaded==1&&released==1&&started==1);
 assert(RTLAirBridge_kern_stop(nullptr,nullptr)==KERN_FAILURE);
 {RTLAirBridge s;assert(s.start(&root));assert(loopsMade==1&&runtimeCalls==1);
  assert(root.strings["OwlyEB1Version"]==RTLAIRLINK_VERSION);assert(root.flags["OwlyEB1ApiAccessReleased"]);
  assert(root.flags["OwlyEB1RuntimeInitSucceeded"]);assert(lastTimer&&lastTimer->armed);
  assert(!s.start(&root));assert(loopsMade==1);
  OwlyStatus::flag("OwlyEB1HooksReady",true);lastTimer->fire();assert(root.flags["OwlyEB1HooksReady"]);
  cleanup(s);assert(deactivateCalls==1&&liveTimers==0);}
 std::cout<<"PASS deferred resources, periodic journal, single start and unload refusal\n";
 reset();fakeOptIn=false;enter();assert(!requested&&!started&&!RTLAirBridge_startSuccess);
 {RTLAirBridge s;assert(s.start(&root));assert(!loopsMade&&!runtimeCalls);assert(root.strings["OwlyEB1BootstrapPhase"]=="inactive-no-optin");cleanup(s);}
 assert(RTLAirBridge_kern_stop(nullptr,nullptr)==KERN_SUCCESS);
 std::cout<<"PASS -owlyeb1off: no API or runtime allocation\n";
 reset();lilu.nextAccess=LiluAPI::Error::TooLate;enter();assert(requested==1&&!loaded&&!released&&!started);
 {RTLAirBridge s;assert(s.start(&root));assert(root.numbers["OwlyEB1LiluAccessResult"]==6);assert(!loopsMade);cleanup(s);}
 std::cout<<"PASS access refusal recorded, no retry, no unowned unlock\n";
 for(auto policy:{LiluAPI::Error::Disabled,LiluAPI::Error::IncompatibleOS}){
  reset();lilu.nextLoad=policy;enter();assert(requested==1&&loaded==1&&released==1&&!started);
  {RTLAirBridge s;assert(s.start(&root));assert(!runtimeCalls&&!loopsMade);cleanup(s);}
 }
 std::cout<<"PASS disabled and incompatible policy never allocate runtime\n";
 reset();enter();fakeParent=false;
 {RTLAirBridge s;assert(!s.start(&root));assert(!loopsMade&&!runtimeCalls);s.free();}
 std::cout<<"PASS parent start failure has no runtime side effects\n";
 reset();enter();fakeLoop=false;
 {RTLAirBridge s;assert(!s.start(&root));assert(!runtimeCalls&&liveLoops==0);assert(!root.flags["OwlyEB1WorkLoopAllocated"]);s.free();}
 std::cout<<"PASS workloop allocation failure stays inactive\n";
 for(bool addFailure:{false,true}){
  reset();enter();if(addFailure)fakeAdd=false;else fakeTimer=false;
  {RTLAirBridge s;assert(!s.start(&root));assert(!runtimeCalls&&!liveLoops&&!liveTimers);s.free();}
 }
 std::cout<<"PASS timer creation and add failure release partial resources\n";
 reset();enter();fakeRuntime=false;
 {RTLAirBridge s;assert(!s.start(&root));assert(runtimeCalls==1&&!liveLoops&&!liveTimers);assert(removeCalls==1&&cancelCalls==1);s.free();}
 std::cout<<"PASS runtime failure removes timer and releases service loop\n";
 reset();enter();fakeArm=false;
 {RTLAirBridge s;assert(!s.start(&root));assert(deactivateCalls==1&&!liveTimers);assert(!root.flags["OwlyEB1StatusTimerAvailable"]);s.free();}
 std::cout<<"PASS initial timer arm failure deactivates runtime\n";
 reset();enter();
 {RTLAirBridge s;assert(s.start(&root));fakeArm=false;lastTimer->fire();assert(deactivateCalls==1&&!lastTimer->armed);assert(!root.flags["OwlyEB1StatusTimerAvailable"]);cleanup(s);}
 std::cout<<"PASS timer re-arm failure cannot leave active unobserved runtime\n";
 reset();enter();fakeResource=false;
 {RTLAirBridge s;assert(s.start(&root));assert(s.strings["OwlyEB1Version"]==RTLAIRLINK_VERSION);cleanup(s);}
 std::cout<<"PASS unavailable IOResources still publishes on service\n";
 reset();moduleReturned=true;root.clear();
 OwlyStatus::number("unknown",99);OwlyStatus::flag(nullptr,true);OwlyStatus::text("OwlyEB1Version",nullptr);
 OwlyStatus::number("OwlyEB1HooksReady",99);OwlyStatus::number("OwlyEB1LastOpenType",123);
 OwlyStatus::flush(nullptr);OwlyStatus::flush(&root);
 assert(!root.numbers.count("unknown")&&!root.numbers.count("OwlyEB1HooksReady"));assert(root.numbers["OwlyEB1LastOpenType"]==123);
 std::thread writer([]{for(unsigned i=0;i<10000;i++)OwlyStatus::number("OwlyEB1LastOpenType",i);});
 for(unsigned i=0;i<100;i++)OwlyStatus::flush(&root);
 writer.join();OwlyStatus::flush(&root);assert(root.numbers["OwlyEB1LastOpenType"]==9999);
 std::cout<<"PASS bounded typed journal, null target and concurrent record/snapshot\n";
 testFileBlocks();
 int order[3]={0,1,2};unsigned permutations=0;
 do{
  for(unsigned stopAt=0;stopAt<=4;stopAt++){
   OwlyReadiness q;assert(!q.ready());
   for(unsigned i=0;i<3;i++){
    if(i==stopAt)q.stop();
    if(order[i]==0)q.routes();else if(order[i]==1)q.frontend(true);else q.runtime();
    assert(q.ready()==(i==2&&stopAt>2));
   }
   q.stop();q.frontend(false);q.frontend(true);q.routes();q.runtime();assert(!q.ready());
  }
  permutations++;
 }while(std::next_permutation(order,order+3));assert(permutations==6);
 {OwlyReadiness q;q.routes();q.frontend(true);assert(!q.ready());q.runtime();assert(q.ready());q.frontend(false);assert(!q.ready());}
 for(unsigned i=0;i<100;i++){
  OwlyReadiness q;std::thread a([&]{q.routes();});std::thread b([&]{q.frontend(true);});std::thread c([&]{q.runtime();q.stop();});
  a.join();b.join();c.join();assert(!q.ready());
 }
 std::cout<<"PASS all readiness orders, revocation and terminal stop under races\n";
 reset();fakeStage=1;enter();assert(started==1&&requested==1&&loaded==1&&released==1);
 {RTLAirBridge s;assert(s.start(&root));assert(!loopsMade&&!timersMade&&!runtimeCalls);assert(root.numbers["OwlyEB1StartupStage"]==1);assert(!root.flags["OwlyEB1RuntimeRequested"]);assert(!root.flags["OwlyEB1HooksReady"]);cleanup(s);}
 assert(owlyStartupPlan.registrationAllowed()&&!owlyStartupPlan.runtimeAllowed()&&!owlyStartupPlan.eventRouteAllowed()&&!owlyStartupPlan.openRouteAllowed());
 std::cout<<"PASS stage1 real bootstrap/service registers without runtime allocation\n";
 reset();fakeStage=2;enter();
 {RTLAirBridge s;assert(s.start(&root));assert(loopsMade==1&&runtimeCalls==1);assert(root.flags["OwlyEB1RuntimeRequested"]);assert(!owlyStartupPlan.eventRouteAllowed()&&!owlyStartupPlan.openRouteAllowed());cleanup(s);}
 std::cout<<"PASS stage2 runtime boundary stays separate from route permissions\n";
 reset();fakeStage=3;enter();assert(owlyStartupPlan.runtimeAllowed()&&owlyStartupPlan.eventRouteAllowed()&&!owlyStartupPlan.openRouteAllowed());
 {RTLAirBridge s;assert(s.start(&root));cleanup(s);}
 std::cout<<"PASS stage3 permits event route but excludes modern open route\n";
 for(uint32_t bad:{0U,5U,0xffffffffU}){
  reset();fakeStage=bad;enter();assert(requested==1&&loaded==1&&released==1&&!started);assert(!RTLAirBridge_startSuccess);assert(!owlyStartupPlan.registrationAllowed());
  {RTLAirBridge s;assert(s.start(&root));assert(!loopsMade&&!runtimeCalls);assert(root.strings["OwlyEB1BootstrapPhase"]=="invalid-stage-inactive");cleanup(s);}
 }
 std::cout<<"PASS invalid stages cannot reach callbacks or allocate runtime\n";
 reset();fakeStage=1;lilu.nextLoad=LiluAPI::Error::Disabled;enter();assert(!started&&!RTLAirBridge_startSuccess);
 {RTLAirBridge s;assert(s.start(&root));assert(!loopsMade&&!runtimeCalls);assert(root.numbers["OwlyEB1ShouldLoadResult"]==5);assert(root.flags["OwlyEB1ApiAccessReleased"]);cleanup(s);}
 std::cout<<"PASS policy off remains observable with stage1 and cannot start plugin\n";
 reset();fakeStagePresent=false;enter();assert(owlyStartupPlan.stage()==4&&started==1);
 {RTLAirBridge s;assert(s.start(&root));assert(loopsMade==1&&runtimeCalls==1);assert(root.flags["OwlyEB1RuntimeRequested"]);cleanup(s);}
 std::cout<<"PASS missing stage argument defaults to full activation\n";
 reset();std::cout<<"RESULT 19 lifecycle/readiness groups passed; mocked kernel APIs, no native boot proof\n";
}
