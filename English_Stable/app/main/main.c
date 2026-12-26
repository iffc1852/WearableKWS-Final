#define M15H_ROUTE 1
/* M15 independent English build-only candidate. No network, storage writes or flashing code. */
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include <stdatomic.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/i2s_pdm.h"
#include "esp_err.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "esp_partition.h"
#include "esp_idf_version.h"
#include "esp_afe_sr_models.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "fixed_g2p.h"
#include "model_path.h"
#include "cn_stream.h"
#include "m16.h"
#include "event_policy.h"
#include "afe_policy.h"
#include "flow_gate.h"
#include "rolling_metric.h"
#include "m19_vad_shadow.h"
#include "m19_afe_contract.h"
#include "m19_replay_input.h"
#include "esp_app_desc.h"
#ifndef M19_VAD_SHADOW
#define M19_VAD_SHADOW 0
#endif
#include "esp_flash.h"

#define RATE 16000
#ifndef M15H_ROUTE
#define M15H_ROUTE 1
#endif
#if M15H_ROUTE == 1
#define M15H_VARIANT "M16F2_IRAM_FIX"
#elif M15H_ROUTE == 2
#define M15H_VARIANT "M15H_B_AFE_ONLY"
#else
#define M15H_VARIANT "M15H_C_DIRECT_PCM"
#endif
#define CHUNK 320
#define QUEUE_DEPTH 16
typedef struct {uint64_t offset,end_us;int16_t pcm[CHUNK];} pcm_frame;
typedef struct {int id;const char *text,*grapheme,*phonemes;} command;
static const command commands[]={
 {1,"I NEED HELP","I NEED HELP","i NmD hfLP"},
 {2,"CALL MY FAMILY","CALL MY FAMILY","KeL Mi FaMcLm"},
 {3,"HELP","help","hfLP"},
 {4,"NEED WATER","NEED WATER","NmD WeTk"},
 {5,"NEED FOOD","NEED FOOD","NmD FoD"},
 {6,"I'M THIRSTY","I'M THIRSTY","iM vkSTm"},
 {7,"I'M HUNGRY","I'M HUNGRY","iM hclGRm"},
 {8,"I'M HURT","I'M HURT","iM hkT"},
 {9,"I CAN'T BREATHE","I CAN'T BREATHE","i KaNT BRmj"},
 {10,"CALL POLICE","CALL POLICE","KeL PcLmS"},
 {11,"CALL AMBULANCE","CALL AMBULANCE","KeL aMBYcLcNS"},
 {12,"EMERGENCY","EMERGENCY","gMkqcNSm"},
 {13,"I'M LOST","I'M LOST","iM LeST"},
 {14,"LEAVE ME ALONE","LEAVE ME ALONE","LmV Mm cLbN"},
 {15,"DON'T TOUCH ME","DON'T TOUCH ME","DbNT Tcp Mm"},
 {16,"FUCK","FUCK","FcK"},
 {17,"BITCH","BITCH","Bgp"},
 {18,"SHIT","SHIT","sgT"},
 {19,"ASSHOLE","ASSHOLE","aShbL"},
 {20,"IDIOT","IDIOT","gDmcT"},
};
_Static_assert(sizeof(commands)/sizeof(commands[0])==20,"M19 command count");
static m19_vad_shadow stop_vad_window;
static QueueHandle_t capture_queue;
static TaskHandle_t capture_task_handle,feed_task_handle,detect_task_handle;
static const esp_afe_sr_iface_t *afe;
static esp_afe_sr_data_t *afe_data;
static esp_mn_iface_t *mn;
static model_iface_data_t *mn_data;
static srmodel_list_t *models;
static int feed_samples,fetch_samples,mn_samples;
static _Atomic bool stopped;
static _Atomic bool capture_ready;
static _Atomic uint32_t fault_code,captured,queue_drop,read_errors,infer_errors;
static DRAM_ATTR _Atomic uint32_t gaps,dma_ovf,dma_irq_count;
static uint32_t dma_irqs_serviced;
static bool dma_fault_handled;
_Static_assert(sizeof(uint32_t)==sizeof(unsigned int), "ISR atomic width must match int");
static _Atomic bool feed_ready,detect_ready;
static _Atomic uint32_t feed_calls,fetch_calls,feed_samples_ok,fetch_samples_ok,feed_errors,feed_zero,fetch_null,fetch_empty,fetch_bad_ret,fetch_bad_ptr,fetch_bad_len,queue_high,fetch_wait_max_us,wait_streak_max;
static _Atomic uint32_t first_error_us;
static _Atomic int first_reason,first_ret,first_bytes;
static m15_event_policy event_policy;
static _Atomic uint32_t events,duplicates,detecting_frames,timeouts;
static _Atomic uint32_t fed,fetched,detections,feed_max_us,detect_max_us,service_max_us,queue_wait_max_us;
static _Atomic uint32_t enqueued_frames,dequeued_frames,mn_frames_ok,mn_samples_ok,assembler_pending;
static _Atomic uint32_t sr_init_done_us,pdm_started_us,feed_ready_us,detect_ready_us,first_backlog_us,first_drop_us;
static _Atomic uint32_t credit_waits,burst_yields,catchup_entries;
enum {M_FEED_CALL,M_FEED_FRAME,M_GATE_WAIT,M_MN,M_SERVICE,M_QUEUE_WAIT,M_AUDIO_DELAY,M_COUNT};
static rolling_metric metrics[M_COUNT],metric_snap[M_COUNT];
static uint32_t metric_work[METRIC_WINDOW];
static portMUX_TYPE metric_mux=portMUX_INITIALIZER_UNLOCKED;
static void observe_us(unsigned id,uint64_t us){
    uint32_t v=us>UINT32_MAX?UINT32_MAX:(uint32_t)us;
    portENTER_CRITICAL(&metric_mux);metric_record(&metrics[id],v);portEXIT_CRITICAL(&metric_mux);
}
static void stamp_once(_Atomic uint32_t *target){uint32_t zero=0;(void)atomic_compare_exchange_strong(target,&zero,(uint32_t)esp_timer_get_time());}

static void memory_report(const char *stage){
    printf("WK_M15_MEMORY stage=%s internal_free=%u internal_min=%u internal_largest=%u psram_free=%u psram_largest=%u heap_min=%u\n",
        stage,(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
        (unsigned)esp_get_minimum_free_heap_size());
}
enum {FAULT_NONE=0,FAULT_PDM=1,FAULT_DMA=2,FAULT_QUEUE=3,FAULT_GAP=4,FAULT_AFE=5,FAULT_MN=6,FAULT_INIT=7};
static void stop_with(uint32_t code){
    uint32_t expected=0;(void)atomic_compare_exchange_strong(&fault_code,&expected,code);atomic_store(&stopped,true);
}
static void stage_fault(int reason,int ret,int bytes){
    int expected=0;
    if(atomic_compare_exchange_strong(&first_reason,&expected,reason)){
        atomic_store(&first_ret,ret);atomic_store(&first_bytes,bytes);
        atomic_store(&first_error_us,(uint64_t)esp_timer_get_time());
    }
    atomic_fetch_add(&infer_errors,1);stop_with(FAULT_AFE);
}
static void task_report(const char *name){
    printf("WK_M15_TASK name=%s core=%d priority=%u\n",name,xPortGetCoreID(),(unsigned)uxTaskPriorityGet(NULL));
}
static void maximum(_Atomic uint32_t *value,uint64_t x){
    uint32_t n=x>UINT32_MAX?UINT32_MAX:(uint32_t)x,old=atomic_load(value);
    while(old<n && !atomic_compare_exchange_weak(value,&old,n)){}
}
static bool IRAM_ATTR on_dma_overflow(i2s_chan_handle_t channel,i2s_event_data_t *event,void *arg){
    (void)channel;(void)event;(void)arg;
    /* One interrupt source, one ISR writer; task never writes this counter.
       Aligned 32-bit load/store only: ELF audit rejects external atomic calls. */
    uint32_t count=atomic_load_explicit(&dma_irq_count,memory_order_relaxed);
    atomic_store_explicit(&dma_irq_count,count+1,memory_order_release);
    return false;
}
/* Task-only handoff: no blocking/printing/task APIs from the ISR. */
static bool service_dma_fault(void){
    uint32_t now=atomic_load_explicit(&dma_irq_count,memory_order_acquire);
    uint32_t delta=now-dma_irqs_serviced;
    if(!delta)return false;
    dma_irqs_serviced=now;
    atomic_fetch_add(&dma_ovf,delta);atomic_fetch_add(&gaps,delta);
    if(!dma_fault_handled){dma_fault_handled=true;stop_with(FAULT_DMA);}
    return true;
}
static void capture_task(void *arg){
    (void)arg;task_report("capture");
    while((!atomic_load(&feed_ready)||!atomic_load(&detect_ready)) && !atomic_load(&stopped))vTaskDelay(1);
#if M19_PCM_REPLAY
    atomic_store(&capture_ready,true);
    printf("WK_M19_REPLAY_BEGIN samples=%u source_sha=%s pdm=0 network=0\n",(unsigned)M19_REPLAY_SAMPLES,M19_REPLAY_SOURCE_SHA);
    TickType_t tick=xTaskGetTickCount();
    for(uint64_t off=0;off<M19_REPLAY_SAMPLES && !atomic_load(&stopped);off+=CHUNK){
        pcm_frame frame={.offset=off,.end_us=(uint64_t)esp_timer_get_time()};
        for(unsigned j=0;j<CHUNK && off+j<M19_REPLAY_SAMPLES;j++)frame.pcm[j]=m19_replay_pcm[off+j];
        atomic_fetch_add(&captured,1);
        if(xQueueSend(capture_queue,&frame,0)!=pdTRUE){atomic_fetch_add(&queue_drop,1);stop_with(FAULT_QUEUE);break;}
        atomic_fetch_add(&enqueued_frames,1);
        vTaskDelayUntil(&tick,pdMS_TO_TICKS(20));
    }
    /* Bounded drain; no input loop, no PDM, no credentials/NVS/network startup. */
    vTaskDelay(pdMS_TO_TICKS(100));
    printf("WK_M19_REPLAY_END captured=%" PRIu32 " fetched=%" PRIu32 " fault=%" PRIu32 "\n",atomic_load(&captured),atomic_load(&fetched),atomic_load(&fault_code));
    atomic_store(&stopped,true);vTaskSuspend(NULL);return;
#endif
    i2s_chan_handle_t rx=NULL;
    i2s_chan_config_t channel=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);
    channel.dma_desc_num=8;channel.dma_frame_num=CHUNK;
    esp_err_t rc=i2s_new_channel(&channel,NULL,&rx);
    i2s_event_callbacks_t callbacks={.on_recv_q_ovf=on_dma_overflow};
    if(rc==ESP_OK)rc=i2s_channel_register_event_callback(rx,&callbacks,NULL);
    i2s_pdm_rx_config_t pdm={.clk_cfg=I2S_PDM_RX_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg=I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_MONO),
        .gpio_cfg={.clk=GPIO_NUM_42,.din=GPIO_NUM_41}};
    if(rc==ESP_OK)rc=i2s_channel_init_pdm_rx_mode(rx,&pdm);
    if(rc==ESP_OK)rc=i2s_channel_enable(rx);
    printf("WK_M15_PDM rc=%d rate=16000 bits=16 channels=1 clk=42 din=41 chunk=320\n",rc);
    if(rc!=ESP_OK){atomic_fetch_add(&read_errors,1);stop_with(FAULT_PDM);}
    else {atomic_store(&pdm_started_us,(uint32_t)esp_timer_get_time());atomic_store(&capture_ready,true);printf("WK_M15_READY pdm=1 afe=1 multinet=1 target_recognition_unverified=1\n");}
    uint64_t offset=0;
    while(!atomic_load(&stopped)){
        if(service_dma_fault())break;
        pcm_frame frame={.offset=offset};size_t bytes=0;
        rc=i2s_channel_read(rx,frame.pcm,sizeof(frame.pcm),&bytes,1000);
        if(service_dma_fault())break;
        frame.end_us=(uint64_t)esp_timer_get_time();
        if(rc!=ESP_OK || bytes!=sizeof(frame.pcm)){
            atomic_fetch_add(&read_errors,1);atomic_fetch_add(&gaps,1);stop_with(FAULT_PDM);break;
        }
        offset+=CHUNK;atomic_fetch_add(&captured,1);
        if(xQueueSend(capture_queue,&frame,0)!=pdTRUE){
            stamp_once(&first_drop_us);atomic_fetch_add(&queue_drop,1);atomic_fetch_add(&gaps,1);stop_with(FAULT_QUEUE);break;
        }
        atomic_fetch_add(&enqueued_frames,1);
        unsigned queued=uxQueueMessagesWaiting(capture_queue);maximum(&queue_high,queued);if(queued>=2)stamp_once(&first_backlog_us);
    }
    (void)service_dma_fault();
    if(rx){(void)i2s_channel_disable(rx);(void)service_dma_fault();(void)i2s_del_channel(rx);}
    vTaskSuspend(NULL);
}
static flow_gate feed_gate_state;
static _Atomic uint32_t direct_frames,direct_samples;
static bool model_step(int16_t *pcm,uint64_t service_start,int vad,float ring);
static int direct_frame(void *ctx,const int16_t *pcm,size_t n){
 (void)ctx;if(atomic_load(&stopped) || n!=(size_t)mn_samples)return -1;
 atomic_fetch_add(&direct_frames,1);atomic_fetch_add(&direct_samples,(uint32_t)n);
 return model_step((int16_t *)pcm,(uint64_t)esp_timer_get_time(),0,0)?0:-1;
}
static _Atomic uint32_t feed_gate_waits,feed_gate_max_us,feed_gate_timeouts;
static int afe_feed_frame(void *context,const int16_t *pcm,size_t n){
    (void)context;
    if(atomic_load(&stopped) || n!=(size_t)feed_samples)return -1;
    uint64_t gate_start=(uint64_t)esp_timer_get_time();
    while(!atomic_load(&stopped)){
        uint64_t now=(uint64_t)esp_timer_get_time();
        bool prior=feed_gate_state.catchup;
        int gate=flow_check(&feed_gate_state,uxQueueMessagesWaiting(capture_queue),atomic_load(&feed_samples_ok),atomic_load(&fetch_samples_ok),(uint32_t)n,(uint32_t)mn_samples*2u);
        if(!prior && feed_gate_state.catchup)atomic_fetch_add(&catchup_entries,1);
        if(gate==FLOW_READY)break;
        if(gate==FLOW_WAIT_CREDIT)atomic_fetch_add(&credit_waits,1);else atomic_fetch_add(&burst_yields,1);
        if(now-gate_start>=100000){atomic_fetch_add(&feed_gate_timeouts,1);atomic_fetch_add(&gaps,1);stage_fault(20,gate,(int)n*2);return -1;}
        atomic_fetch_add(&feed_gate_waits,1);vTaskDelay(1);flow_yielded(&feed_gate_state);
    }
    if(atomic_load(&stopped))return -1;
    uint64_t gate_wait=(uint64_t)esp_timer_get_time()-gate_start;maximum(&feed_gate_max_us,gate_wait);observe_us(M_GATE_WAIT,gate_wait);
    uint64_t start=(uint64_t)esp_timer_get_time();atomic_fetch_add(&feed_calls,1);int rc=afe->feed(afe_data,pcm);
    uint64_t call_us=(uint64_t)esp_timer_get_time()-start;maximum(&feed_max_us,call_us);observe_us(M_FEED_CALL,call_us);
    if(!m19_feed_return_ok(rc,n)){
        atomic_fetch_add(&feed_errors,1);atomic_fetch_add(&gaps,1);
        if(rc==0)atomic_fetch_add(&feed_zero,1); /* zero is not success in the pinned 1mic archive; preserve fail-stop */
        stage_fault(rc==0?11:10,rc,(int)(n*sizeof(int16_t)));return -1;
    }
    atomic_fetch_add(&fed,1);atomic_fetch_add(&feed_samples_ok,(uint32_t)n);flow_accepted(&feed_gate_state);return 0;
}
static void feed_task(void *arg){
    (void)arg;task_report("feed");
    cn_stream *stream=heap_caps_aligned_alloc(16,sizeof(cn_stream),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!stream || !cn_init(stream,(size_t)feed_samples)){stop_with(FAULT_INIT);vTaskSuspend(NULL);}
    atomic_store(&feed_ready_us,(uint32_t)esp_timer_get_time());atomic_store(&feed_ready,true);
    while(!atomic_load(&stopped)){
        pcm_frame frame;
        uint64_t dequeue_start=(uint64_t)esp_timer_get_time();
        if(xQueueReceive(capture_queue,&frame,pdMS_TO_TICKS(100))!=pdTRUE)continue;
        flow_queue_wait(&feed_gate_state,(uint64_t)esp_timer_get_time()-dequeue_start);atomic_fetch_add(&dequeued_frames,1);
        uint64_t queue_wait=(uint64_t)esp_timer_get_time()-frame.end_us;maximum(&queue_wait_max_us,queue_wait);observe_us(M_QUEUE_WAIT,queue_wait);
        uint64_t frame_start=(uint64_t)esp_timer_get_time();
        bool pushed=cn_push(stream,frame.pcm,CHUNK,frame.offset,M15H_ROUTE==3?direct_frame:afe_feed_frame,NULL);
        observe_us(M_FEED_FRAME,(uint64_t)esp_timer_get_time()-frame_start);
        observe_us(M_AUDIO_DELAY,(uint64_t)esp_timer_get_time()-frame.end_us+20000);
        atomic_store(&assembler_pending,(uint32_t)stream->filled);
        if(!pushed){
            if(!atomic_load(&stopped)){atomic_fetch_add(&gaps,1);stop_with(FAULT_GAP);}break;
        }
    }
    if (stream) {
        heap_caps_free(stream);
    }
    vTaskSuspend(NULL);
}
static void detect_task(void *arg){
    (void)arg;task_report("fetch_detect");uint64_t seq=0,last_valid=0;unsigned waits=0;
    atomic_store(&detect_ready_us,(uint32_t)esp_timer_get_time());atomic_store(&detect_ready,true);
    while(!atomic_load(&capture_ready) && !atomic_load(&stopped))vTaskDelay(pdMS_TO_TICKS(10));
    last_valid=(uint64_t)esp_timer_get_time();
    while(!atomic_load(&stopped)){
        uint64_t service_start=(uint64_t)esp_timer_get_time();
        atomic_fetch_add(&fetch_calls,1);
        afe_fetch_result_t *result=afe->fetch_with_delay(afe_data,pdMS_TO_TICKS(seq==0?1000:200));
        uint64_t after_fetch=(uint64_t)esp_timer_get_time();
        maximum(&fetch_wait_max_us,after_fetch-service_start);
        if(atomic_load(&stopped))break;
        int reason=m15b_fetch_classify(result!=NULL,result?result->ret_value:0,result && result->data,result?result->data_size:0,mn_samples*(int)sizeof(int16_t));
        if(reason==AFE_NULL || reason==AFE_WAIT_EMPTY){
            if(reason==AFE_NULL)atomic_fetch_add(&fetch_null,1);else atomic_fetch_add(&fetch_empty,1);
            waits++;maximum(&wait_streak_max,waits);
            if(m15b_wait_exhausted(waits,after_fetch-last_valid)){
                atomic_fetch_add(&gaps,1);stage_fault(reason==AFE_NULL?12:13,result?result->ret_value:0,result?result->data_size:0);break;
            }
            vTaskDelay(1);continue; /* bounded wait only; no zero fill or replay */
        }
        if(reason!=AFE_VALID){
            if(reason==AFE_BAD_RET)atomic_fetch_add(&fetch_bad_ret,1);
            if(reason==AFE_BAD_POINTER)atomic_fetch_add(&fetch_bad_ptr,1);
            if(reason==AFE_BAD_LENGTH)atomic_fetch_add(&fetch_bad_len,1);
            atomic_fetch_add(&gaps,1);stage_fault(14+reason,result?result->ret_value:0,result?result->data_size:0);break;
        }
        waits=0;last_valid=after_fetch;
        atomic_fetch_add(&fetch_samples_ok,(uint32_t)mn_samples);seq++;
        atomic_fetch_add(&fetched,1);
#if M15H_ROUTE == 2
        if(atomic_load(&fetched)%32==0)printf("WK_M15H_AFE_ONLY frames=%" PRIu32 " samples=%" PRIu32 " detect_calls=0\n",atomic_load(&fetched),atomic_load(&fetch_samples_ok));
        vTaskDelay(1);
#else
        if(!model_step(result->data,service_start,(int)result->vad_state,result->ringbuff_free_pct))break;
#endif
    }
    vTaskSuspend(NULL);
}
static bool model_step(int16_t *pcm,uint64_t service_start,int vad,float ring){
 static uint64_t seq=0,processed_samples=0;
        uint64_t start=(uint64_t)esp_timer_get_time();
#if M19_VAD_SHADOW
        m19_vad_add(&stop_vad_window,(processed_samples+(uint64_t)mn_samples)*1000000/RATE,vad);
#endif
        esp_mn_state_t state=mn->detect(mn_data,pcm);
        uint64_t end=(uint64_t)esp_timer_get_time();seq++;processed_samples+=(uint64_t)mn_samples;
        maximum(&detect_max_us,end-start);maximum(&service_max_us,end-service_start);observe_us(M_MN,end-start);observe_us(M_SERVICE,end-service_start);
        if(state==ESP_MN_STATE_DETECTED){
            esp_mn_results_t *r=mn->get_results(mn_data);
            if(!r || r->num<1 || r->num>ESP_MN_RESULT_MAX_NUM){atomic_fetch_add(&infer_errors,1);stop_with(FAULT_MN);return false;}
            for(int i=0;i<r->num;i++){
                if(r->command_id[i]<1 || r->command_id[i]>(int)(sizeof(commands)/sizeof(commands[0])) || !isfinite(r->prob[i]) || r->prob[i]<0 || r->prob[i]>1){atomic_fetch_add(&infer_errors,1);stop_with(FAULT_MN);return false;}
                atomic_fetch_add(&detections,1);
                int accepted=(i==0)?m15_event_accept(&event_policy,(unsigned)r->command_id[i],end):0;
#if M19_VAD_SHADOW
                if(r->command_id[i]==1){
                    m19_vad_view view=m19_vad_check(&stop_vad_window,processed_samples*1000000/RATE,(unsigned)(mn_samples*1000/RATE));
                    printf("WK_M19_NEED_HELP_SHADOW score=%.9g vad_frames=%u vad_speech=%u vad_ratio_pct=%u vad_longest_ms=%u candidate=%d original_accept=%d queue_drop=%" PRIu32 " mn_us=%" PRIu64 " alignment=SAMPLE_CLOCK_VAD_LATENCY_UNVERIFIED filter_enabled=0\n",
                      (double)r->prob[i],view.frames,view.speech_frames,view.ratio_pct,view.longest_ms,view.candidate,accepted,atomic_load(&queue_drop),end-start);
                }
#endif
                if(i==0){if(accepted)atomic_fetch_add(&events,1);else atomic_fetch_add(&duplicates,1);}
                if(i==0 && accepted)(void)m16_submit((unsigned)r->command_id[i],r->prob[i],seq,end,processed_samples);
                if(i==0)
                    printf("WK_M19_DIAGNOSTIC command_id=%d category=%s eligibility=1 mode=BUILD_SELECTED raw_saved=0\n",r->command_id[i],
                        r->command_id[i]<=3?"CORE":r->command_id[i]<=7?"LIFE_NEED":r->command_id[i]<=15?"DANGER":"PROFANITY");
                printf("WK_M15_EVENT seq=%" PRIu64 " command_id=%d text=%s raw_rank=%d accepted=%d event_seq=%" PRIu32 " dedup_ms=600 model_native=1\n",
                    seq,r->command_id[i],commands[r->command_id[i]-1].text,i+1,accepted,atomic_load(&events));
                printf("WK_M15_RESULT seq=%" PRIu64 " command_id=%d rank=%d native_prob=%.9g mn_us=%" PRIu64 " fetch_mn_service_us=%" PRIu64 " result_uptime_us=%" PRIu64 " processed_samples=%" PRIu64 " clock_alignment=unverified\n",
                    seq,r->command_id[i],i+1,(double)r->prob[i],end-start,end-service_start,end,processed_samples);
            }
            /* Decoder state only: no USB/chip reset. Remain listening without a WakeNet gate. */
            mn->clean(mn_data);
        }else if(state==ESP_MN_STATE_TIMEOUT){atomic_fetch_add(&timeouts,1);mn->clean(mn_data);}
        else if(state!=ESP_MN_STATE_DETECTING){atomic_fetch_add(&infer_errors,1);stop_with(FAULT_MN);return false;}
        else {atomic_fetch_add(&detecting_frames,1);}
        if(seq%32==0)printf("WK_M15_STATE seq=%" PRIu64 " state=%d no_command=%d per_class_scores_available=0 raw_detections=%" PRIu32 " events=%" PRIu32 " duplicates=%" PRIu32 " timeouts=%" PRIu32 " detecting_frames=%" PRIu32 " vad_state=%d\n",seq,(int)state,state!=ESP_MN_STATE_DETECTED,atomic_load(&detections),atomic_load(&events),atomic_load(&duplicates),atomic_load(&timeouts),atomic_load(&detecting_frames),vad);
        if(seq%32==0 && M15H_ROUTE!=3)printf("WK_M15_TIMING seq=%" PRIu64 " mn_us=%" PRIu64 " fetch_mn_service_us=%" PRIu64 " processed_samples=%" PRIu64 " afe_ringbuff_free_pct_native=%.6g\n",seq,end-start,end-service_start,processed_samples,(double)ring);
#if M15H_ROUTE == 1
        if(flow_detect_delay(uxQueueMessagesWaiting(capture_queue),seq))vTaskDelay(1);
#else
        vTaskDelay(1);
#endif
        if(seq%32==0 && M15H_ROUTE==3)printf("WK_M15H_DIRECT frames=%" PRIu32 " samples=%" PRIu32 " mn_us=%" PRIu64 " service_us=%" PRIu64 " afe_bypassed=1\n",atomic_load(&direct_frames),atomic_load(&direct_samples),end-start,end-service_start);
 if(!atomic_load(&stopped)){atomic_fetch_add(&mn_frames_ok,1);atomic_fetch_add(&mn_samples_ok,(uint32_t)mn_samples);}
 return !atomic_load(&stopped);
}
static bool init_sr(void){
    const esp_partition_t *partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,"model");
    if(!partition){printf("WK_M15_MODEL rc=missing_partition label=model\n");return false;}
    models=esp_srmodel_init("model");if(!models)return false;
    char *name=esp_srmodel_filter(models,"mn","en");
    if(!name || strcmp(name,"mn7_en")!=0){printf("WK_M15_MODEL rc=unexpected_model\n");return false;}
#if M15H_ROUTE != 2
    mn=esp_mn_handle_from_name(name);if(!mn)return false;
    memory_report("before_multinet");
    mn_data=mn->create(name,6000);if(m16b_registration_faults()){printf("WK_M16B_REGISTRY status=unexpected_text fail_closed=1\n");return false;}if(!mn_data || mn->get_samp_rate(mn_data)!=RATE)return false;
    memory_report("after_multinet");
    if(!mn->get_language(mn_data) || strcmp(mn->get_language(mn_data),ESP_MN_ENGLISH)!=0)return false;
    if(esp_mn_commands_alloc(mn,mn_data)!=ESP_OK)return false;
    for(size_t i=0;i<sizeof(commands)/sizeof(commands[0]);i++){
        esp_err_t rc=esp_mn_commands_phoneme_add(commands[i].id,commands[i].grapheme,commands[i].phonemes);
        printf("WK_M15_COMMAND id=%d text=%s grapheme=%s rc=%d\n",commands[i].id,commands[i].text,commands[i].grapheme,rc);
        if(rc!=ESP_OK)return false;
    }
    if(esp_mn_commands_update()!=NULL || m16b_registration_faults())return false;
    printf("WK_M16B_REGISTRY entries=%u unknown=%u dynamic_g2p=0\n",m16b_registry_entries(),m16b_registration_faults());
    for(int i=0;i<(int)(sizeof(commands)/sizeof(commands[0]));i++){
        const esp_mn_phrase_t *phrase=esp_mn_commands_get_from_index(i);
        if(!phrase || phrase->command_id!=commands[i].id || strcmp(phrase->string,commands[i].grapheme)!=0 || !phrase->phonemes || strcmp(phrase->phonemes,commands[i].phonemes)!=0)return false;
    }
    if(esp_mn_commands_get_from_index((int)(sizeof(commands)/sizeof(commands[0])))!=NULL)return false;
    memory_report("after_commands");
    mn->print_active_speech_commands(mn_data);
#endif
#if M15H_ROUTE == 3
    feed_samples=mn->get_samp_chunksize(mn_data);mn_samples=feed_samples;fetch_samples=0;
    if(mn_samples<1 || mn_samples>CN_MAX_FEED || mn->get_samp_rate(mn_data)!=RATE)return false;
    printf("WK_M15H_DIRECT_READY model=mn7_en rate=16000 channels=1 bits=16 frame_samples=%d afe_bypassed=1 wake_required=0\n",mn_samples);return true;
#endif
    afe_config_t *cfg=afe_config_init("M",models,AFE_TYPE_SR,AFE_MODE_LOW_COST);
    if(!cfg)return false;
    cfg->aec_init=false;cfg->se_init=false;cfg->wakenet_init=false;
    cfg->ns_init=true;cfg->afe_ns_mode=AFE_NS_MODE_WEBRTC;cfg->ns_model_name=NULL;
    cfg->vad_init=(M15H_ROUTE==2)||M19_VAD_SHADOW;cfg->vad_model_name=NULL;cfg->vad_min_speech_ms=128;cfg->agc_init=false;
    if(M15H_ROUTE==1)cfg->vad_delay_ms=0; /* continuous Fetch: no onset PCM cache replay */
    cfg->fixed_first_channel=true;cfg->fixed_output_channel=true;
    cfg->memory_alloc_mode=AFE_MEMORY_ALLOC_MORE_PSRAM;cfg->afe_ringbuf_size=8;
    cfg->afe_perferred_core=0;cfg->afe_perferred_priority=7;
    printf("WK_M15_SCHED capture_core=0 capture_priority=8 feed_core=0 feed_priority=4 afe_preferred_core=0 afe_preferred_priority=7 fetch_detect_core=1 fetch_detect_priority=6 queue_depth=16 afe_ring_frames=8 variant=M15H worker_creation_depends_on_pipeline=1\n");
    cfg=afe_config_check(cfg);
    if(!cfg || (M15H_ROUTE==1 && cfg->vad_init!=M19_VAD_SHADOW) || cfg->wakenet_init || (M15H_ROUTE==1 && (cfg->vad_delay_ms!=0 || cfg->vad_min_speech_ms!=128)) || cfg->pcm_config.total_ch_num!=1 || cfg->pcm_config.sample_rate!=RATE)return false;
    printf("WK_M15H_CONFIG route=%d input_format=M mic_num=%d total_ch_num=%d rate=%d vad_enabled=%d vad_min_speech_ms=%d vad_delay_ms=%d afe_ring_frames=%d preferred_core=%d preferred_priority=%d ns_webrtc=1\n",M15H_ROUTE,cfg->pcm_config.mic_num,cfg->pcm_config.total_ch_num,cfg->pcm_config.sample_rate,cfg->vad_init,cfg->vad_min_speech_ms,cfg->vad_delay_ms,cfg->afe_ringbuf_size,cfg->afe_perferred_core,cfg->afe_perferred_priority);
    afe=esp_afe_handle_from_config(cfg);
    if(!afe){afe_config_free(cfg);return false;}
    afe_data=afe->create_from_config(cfg);afe_config_free(cfg);
    if(!afe_data)return false;
    memory_report("after_afe");
    feed_samples=afe->get_feed_chunksize(afe_data);fetch_samples=afe->get_fetch_chunksize(afe_data);mn_samples=(M15H_ROUTE==2)?fetch_samples:mn->get_samp_chunksize(mn_data);
    if(feed_samples<1 || feed_samples>CN_MAX_FEED || fetch_samples!=mn_samples || afe->get_feed_channel_num(afe_data)!=1 || afe->get_fetch_channel_num(afe_data)!=1 || afe->get_samp_rate(afe_data)!=RATE)return false;
    if(!m19_afe_budget_ok(M19_VAD_SHADOW,128,0,8,(unsigned)feed_samples,(unsigned)fetch_samples,(unsigned)mn_samples*2u))return false;
    printf("WK_M19_AFE_CONTRACT vad_delay_ms=0 reserve_bound_bytes=4096 ring_bytes=8192 feed_zero_is_success=0 hardware_validated=0\n");
    afe->print_pipeline(afe_data);
    printf("WK_M15H_CONTRACT route=%d feed_samples=%d feed_channels=%d feed_bytes=%d fetch_samples=%d fetch_channels=%d fetch_bytes=%d capture_samples=320 capture_bytes=640 assembler_capacity_samples=%d pointer_lifetime=synchronous_only\n",M15H_ROUTE,feed_samples,afe->get_feed_channel_num(afe_data),feed_samples*2*afe->get_feed_channel_num(afe_data),fetch_samples,afe->get_fetch_channel_num(afe_data),fetch_samples*2*afe->get_fetch_channel_num(afe_data),CN_MAX_FEED);
    printf("WK_M15_SR_READY model=%s partition_offset=0x%" PRIx32 " partition_bytes=%" PRIu32 " feed_samples=%d fetch_samples=%d mn_samples=%d wake_required=0 continuous_candidate=1 native_threshold=unchanged frame_rate=16000 no_vad_or_wake_gate=1\n",name,partition->address,partition->size,feed_samples,fetch_samples,mn_samples);
    return true;
}
static void flow_report(void){
    static uint64_t last_us;static uint32_t previous[5];
    uint64_t now=(uint64_t)esp_timer_get_time(),dt=last_us?now-last_us:now;
    uint32_t current[5]={atomic_load(&captured),atomic_load(&enqueued_frames),atomic_load(&feed_samples_ok),atomic_load(&fetch_samples_ok),atomic_load(&mn_samples_ok)};
    uint32_t rate[5];for(unsigned i=0;i<5;i++){uint64_t delta=(uint32_t)(current[i]-previous[i]);if(i<2)delta*=CHUNK;rate[i]=dt?(uint32_t)(delta*1000000u/dt):0;previous[i]=current[i];}last_us=now;
    portENTER_CRITICAL(&metric_mux);memcpy(metric_snap,metrics,sizeof(metrics));portEXIT_CRITICAL(&metric_mux);
    uint32_t p50[M_COUNT],p95[M_COUNT];for(unsigned i=0;i<M_COUNT;i++){p50[i]=metric_percentile(&metric_snap[i],50,metric_work);p95[i]=metric_percentile(&metric_snap[i],95,metric_work);}
    printf("WK_M15J_FLOW variant=M15J_A uptime_us=%" PRIu64 " interval_us=%" PRIu64 " capture_sps=%u enqueue_sps=%u feed_sps=%u fetch_sps=%u mn_sps=%u generated_samples=%" PRIu64 " enqueued_samples=%" PRIu64 " dequeued_samples=%" PRIu64 " accepted_samples=%" PRIu32 " fetched_samples=%" PRIu32 " mn_samples=%" PRIu32 " queue=%u/%d queue_high=%" PRIu32 " assembler_pending=%" PRIu32 " credit_wait_ticks=%" PRIu32 " burst_yields=%" PRIu32 " catchup_entries=%" PRIu32 " pipeline_credit_samples=%d private_ring_occupancy=NOT_MEASURED\n",
      now,dt,(unsigned)rate[0],(unsigned)rate[1],(unsigned)rate[2],(unsigned)rate[3],(unsigned)rate[4],(uint64_t)current[0]*CHUNK,(uint64_t)current[1]*CHUNK,(uint64_t)atomic_load(&dequeued_frames)*CHUNK,current[2],current[3],current[4],(unsigned)uxQueueMessagesWaiting(capture_queue),QUEUE_DEPTH,atomic_load(&queue_high),atomic_load(&assembler_pending),atomic_load(&credit_waits),atomic_load(&burst_yields),atomic_load(&catchup_entries),mn_samples*2);
    printf("WK_M15J_LATENCY scope=rolling_last128 us=1 feed_call_p50=%u feed_call_p95=%u feed_frame_p50=%u feed_frame_p95=%u gate_wait_p50=%u gate_wait_p95=%u mn_p50=%u mn_p95=%u service_p50=%u service_p95=%u queue_wait_p50=%u queue_wait_p95=%u audio_delay_est_p50=%u audio_delay_est_p95=%u mn_count=%" PRIu64 " gate_wait_total_us=%" PRIu64 "\n",(unsigned)p50[0],(unsigned)p95[0],(unsigned)p50[1],(unsigned)p95[1],(unsigned)p50[2],(unsigned)p95[2],(unsigned)p50[3],(unsigned)p95[3],(unsigned)p50[4],(unsigned)p95[4],(unsigned)p50[5],(unsigned)p95[5],(unsigned)p50[6],(unsigned)p95[6],metric_snap[M_MN].count,metric_snap[M_GATE_WAIT].sum);
    printf("WK_M15J_INIT sr_done_us=%" PRIu32 " feed_ready_us=%" PRIu32 " detect_ready_us=%" PRIu32 " pdm_started_us=%" PRIu32 " first_queue_backlog_us=%" PRIu32 " first_drop_us=%" PRIu32 " timestamp_bits=32\n",atomic_load(&sr_init_done_us),atomic_load(&feed_ready_us),atomic_load(&detect_ready_us),atomic_load(&pdm_started_us),atomic_load(&first_backlog_us),atomic_load(&first_drop_us));
}

int m16_audio_ready(void){return atomic_load(&capture_ready)&&!atomic_load(&stopped);}
void app_main(void){
    printf("WK_M15_BOOT candidate=M15_MN7_EN variant=%s esp_sr=2.6.1 idf=%s reset_reason=%d deployment_clearance=0\n",M15H_VARIANT,esp_get_idf_version(),(int)esp_reset_reason());
    char app_sha[65];esp_app_get_elf_sha256(app_sha,sizeof(app_sha));
    printf("WK_M19_ID elf_sha256=%s replay=%d\n",app_sha,M19_PCM_REPLAY);
    uint32_t flash_bytes=0;
    if(esp_flash_get_size(NULL,&flash_bytes)!=ESP_OK || flash_bytes!=8388608){printf("WK_M15_STOP reason=flash_size\n");return;}
    memory_report("boot");
    if(!esp_psram_is_initialized()){printf("WK_M15_STOP reason=psram_not_ready\n");return;}
    printf("WK_M15_PSRAM bytes=%u\n",(unsigned)esp_psram_get_size());
    if(esp_psram_get_size()!=8388608){printf("WK_M15_STOP reason=psram_size\n");return;}
    capture_queue=xQueueCreate(QUEUE_DEPTH,sizeof(pcm_frame));
    if(!capture_queue || !init_sr()){stop_with(FAULT_INIT);printf("WK_M15_STOP reason=initialization_failed\n");return;}
    atomic_store(&sr_init_done_us,(uint32_t)esp_timer_get_time());
    atomic_store(&sr_init_done_us,(uint32_t)esp_timer_get_time());
#if M15H_ROUTE == 3
    atomic_store(&detect_ready_us,(uint32_t)esp_timer_get_time());atomic_store(&detect_ready,true);
    if(xTaskCreatePinnedToCore(feed_task,"cn_direct",12288,NULL,6,&feed_task_handle,1)!=pdPASS ||
       xTaskCreatePinnedToCore(capture_task,"cn_capture",8192,NULL,8,&capture_task_handle,0)!=pdPASS){stop_with(FAULT_INIT);}
#else
    if(xTaskCreatePinnedToCore(detect_task,"cn_detect",12288,NULL,6,&detect_task_handle,1)!=pdPASS ||
       xTaskCreatePinnedToCore(feed_task,"cn_feed",8192,NULL,4,&feed_task_handle,0)!=pdPASS ||
       xTaskCreatePinnedToCore(capture_task,"cn_capture",8192,NULL,8,&capture_task_handle,0)!=pdPASS){stop_with(FAULT_INIT);}
#endif
    memory_report("after_tasks");
#if !M19_PCM_REPLAY
    printf("WK_M16_INIT worker_rc=%d credentials=RAM_only persistence=NVS_v1_bounded\n",m16_start());
#endif
    bool reported_stop=false;
    for(;;){
        printf("WK_M19_ID elf_sha256=%s replay=%d\n",app_sha,M19_PCM_REPLAY);
        printf("WK_M19_MODE diag_no_telegram=%d pcm_replay=%d vad_shadow=%d filter_enabled=0\n",M19_DIAG_NO_TELEGRAM,M19_PCM_REPLAY,M19_VAD_SHADOW);
        printf("WK_M15_RES uptime_us=%" PRIu64 " heap=%u internal=%u psram=%u heap_min=%u queue=%u/%d captured=%" PRIu32 " fed=%" PRIu32 " fetched=%" PRIu32 " detections=%" PRIu32 " queue_drop=%" PRIu32 " gaps=%" PRIu32 " read_errors=%" PRIu32 " dma_ovf=%" PRIu32 " infer_errors=%" PRIu32 " stopped=%u fault_code=%" PRIu32 " feed_max_us=%" PRIu32 " mn_max_us=%" PRIu32 " fetch_mn_service_max_us=%" PRIu32 " queue_wait_max_us=%" PRIu32 " capture_hwm=%u feed_hwm=%u detect_hwm=%u\n",
            (uint64_t)esp_timer_get_time(),(unsigned)esp_get_free_heap_size(),(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
            (unsigned)esp_get_minimum_free_heap_size(),(unsigned)uxQueueMessagesWaiting(capture_queue),QUEUE_DEPTH,
            atomic_load(&captured),atomic_load(&fed),atomic_load(&fetched),atomic_load(&detections),atomic_load(&queue_drop),atomic_load(&gaps),atomic_load(&read_errors),atomic_load(&dma_ovf),atomic_load(&infer_errors),(unsigned)atomic_load(&stopped),atomic_load(&fault_code),
            atomic_load(&feed_max_us),atomic_load(&detect_max_us),atomic_load(&service_max_us),atomic_load(&queue_wait_max_us),
            capture_task_handle?(unsigned)uxTaskGetStackHighWaterMark(capture_task_handle):0,feed_task_handle?(unsigned)uxTaskGetStackHighWaterMark(feed_task_handle):0,detect_task_handle?(unsigned)uxTaskGetStackHighWaterMark(detect_task_handle):0);
        printf("WK_M15_AFE_DIAG feed_calls=%" PRIu32 " fetch_calls=%" PRIu32 " feed_samples=%" PRIu32 " fetch_samples=%" PRIu32 " feed_errors=%" PRIu32 " feed_zero_backpressure=%" PRIu32 " fetch_null=%" PRIu32 " fetch_empty_wait=%" PRIu32 " fetch_bad_ret=%" PRIu32 " fetch_bad_ptr=%" PRIu32 " fetch_bad_len=%" PRIu32 " wait_streak_max=%" PRIu32 " fetch_wait_max_us=%" PRIu32 " queue_high=%" PRIu32 " first_error_us=%" PRIu32 " first_reason=%d first_ret=%d first_bytes=%d internal_largest=%u psram_largest=%u\n",
          atomic_load(&feed_calls),atomic_load(&fetch_calls),atomic_load(&feed_samples_ok),atomic_load(&fetch_samples_ok),atomic_load(&feed_errors),atomic_load(&feed_zero),atomic_load(&fetch_null),atomic_load(&fetch_empty),atomic_load(&fetch_bad_ret),atomic_load(&fetch_bad_ptr),atomic_load(&fetch_bad_len),atomic_load(&wait_streak_max),atomic_load(&fetch_wait_max_us),atomic_load(&queue_high),atomic_load(&first_error_us),atomic_load(&first_reason),atomic_load(&first_ret),atomic_load(&first_bytes),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
        printf("WK_M15_FEED_GATE waits=%" PRIu32 " max_us=%" PRIu32 " timeouts=%" PRIu32 " credit_samples=%d wait_limit_us=100000 pace=bounded_catchup no_fixed_10ms=1 burst_max=4 normal_burst=2\n",atomic_load(&feed_gate_waits),atomic_load(&feed_gate_max_us),atomic_load(&feed_gate_timeouts),mn_samples*2);
        printf("WK_M15H_ROUTE route=%d direct_frames=%" PRIu32 " direct_samples=%" PRIu32 " multinet_enabled=%d afe_enabled=%d\n",M15H_ROUTE,atomic_load(&direct_frames),atomic_load(&direct_samples),M15H_ROUTE!=2,M15H_ROUTE!=3);
        if(atomic_load(&stopped) && !reported_stop){printf("WK_M15_STOP fault_code=%" PRIu32 " automatic_restart=0\n",atomic_load(&fault_code));reported_stop=true;}
        flow_report();
#if !M19_PCM_REPLAY
        static unsigned report_count;if(++report_count%5==0)m16_report();
#endif
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

const uint32_t m15_resource_sizes[4]={sizeof(pcm_frame)*QUEUE_DEPTH,sizeof(cn_stream),8192+8192+12288,0};
