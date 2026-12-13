#ifdef POPSWIDE_HOST_TEST
#include "psp_test_api.h"
#else
#include <pspkernel.h>
#include <pspinit.h>
#include <pspsysmem_kernel.h>
#include <pspsysclib.h>
#include <pspiofilemgr.h>
#include <pspctrl.h>
#include <psploadcore.h>
#include <pspdisplay.h>
#include <pspge.h>
#endif
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "indexed_db.h"
#include "osd.h"
#include "preferences.h"
#include "compatibility.h"
#include "presentation.h"
#include "native_pops.h"

PSP_MODULE_INFO("POPSWide", 0x1000, 0, 5);
#define RAM_BASE 0x09800000U
#define RAM_SIZE 0x200000U
#define PATCH_CHORD (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER | PSP_CTRL_SELECT)
#define CAPTURE_CHORD (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER | PSP_CTRL_START)
static volatile int running;
static SceUID worker=-1, db_fd=-1;
static char directory[80];
static char plugin_directory[80];
static const char *startup_stage="module_start";
static int startup_error,config_opened;
static const char *disc_stage="not inspected";
static const char *disc_format="not inspected";
static unsigned int disc_prefix;
static int disc_error;
static PwProgram program, candidate;
static PwVmState vm;
static PwIndex index_file;
typedef struct {
    unsigned int manual,unrestorable,guard_missed,signature_missed,policy_gated;
} SelectionStats;
static SelectionStats selection_stats;
static unsigned int started, log_used, log_writes, log_dropped, capture_active, capture_finalizing;
static char log_buffer[8192];
static unsigned int run_count, guard_misses, condition_fails, restore_conflicts, guards_applied;
static int preference=PW_PREF_UNSET;
/* RAM restoration cannot undo arbitrary game state or prove POPS JIT refresh. */
static int session_wrote_patch;
static int experimental_database;
static int experimental_manual;
static char running_serial[11];
static PwNative native;
static int current_method,restart_required,saved_method;
static unsigned int capture_vertices,capture_time;
static unsigned int failure_seen,report_sequence,osd_attempts,osd_draw_count,osd_invalid;
static unsigned int failure_count,failure_suppressed;
static int report_storage_failed,report_quota_full;
static unsigned int last_frame,last_stride,last_format,runtime_fw;
static const char *community_reason="not inspected";
static int osd_force,osd_bridge_disabled;
static unsigned int native_probe_started,native_probe_checked,native_probe_done,native_probe_changed,native_probe_clamped;
static unsigned int native_probe_hits[2];
static PwGteObservation native_probe_samples[2];
typedef struct {
    int enabled, fullscreen, automatic, candidates, unconditional, diagnostic, osd, osd_startup, osd_toggle, experimental;
    int generic,presentation_auto,presentation_fit,generic_metrics,generic_probe,failure_logs;
    unsigned int failure_log_limit;
    unsigned int osd_duration_ms;
    char blacklist[512];
    char experimental_choices[512];
} Options;
static Options options;
static void log_event(const char *format, ...);
static void failure_log(unsigned int kind,const char *reason);
static const char *osd_message;
static const char *runtime_label="POPSWIDE: INITIALIZING";
static unsigned int osd_remaining,osd_last,osd_reported,osd_ready_since,osd_queued;
static unsigned int osd_notification_draws;
static unsigned int osd_reminder;
static PwOsdLayer osd_layer;
static void osd_cleanup(void) {
    unsigned int i,restored=pw_osd_clear(&osd_layer);
    if(restored) for(i=0;i<2;++i) {
        PwOsdSurface *s=osd_layer.surfaces+i;
        if(s->framebuffer) sceKernelDcacheWritebackInvalidateRange(s->framebuffer,(unsigned int)s->stride*19U*(s->format==3?4U:2U));
    }
    if(restored) log_event("OSD_CLEAR unchanged_owned_cells=%u\n",restored);
}
static void osd_show(const char *message) {
    if(options.osd && !osd_bridge_disabled) {osd_cleanup();osd_message=message;osd_reported=0;osd_force=0;
        osd_remaining=options.osd_duration_ms*1000U;osd_last=0;osd_ready_since=0;osd_notification_draws=0;osd_queued=sceKernelGetSystemTimeLow();}
}
static int osd_frame(int sync,int draw) {
    void *framebuffer=0,*vram;int stride=0,format=0;
    uintptr_t address,base;unsigned int bytes,size,j,nonblack=0;
    ++osd_attempts;
    if(sceDisplayGetFrameBuf(&framebuffer,&stride,&format,sync)<0 ||
       !framebuffer || stride<480 || stride>1024 || format<0 || format>3) {
        ++osd_invalid;
        if(!osd_reported) {log_event("OSD_UNAVAILABLE framebuffer/format\n");osd_reported=1;}
        return 0;
    }
    vram=sceGeEdramGetAddr();size=sceGeEdramGetSize();
    last_frame=(unsigned int)(uintptr_t)framebuffer;last_stride=(unsigned int)stride;last_format=(unsigned int)format;
    address=(uintptr_t)framebuffer&0x1FFFFFFFU;base=(uintptr_t)vram&0x1FFFFFFFU;
    bytes=(unsigned int)stride*272U*(format==3?4U:2U);
    if(!vram || size<0x200000U || size>0x400000U || address<base ||
       address-base>size || bytes>size-(unsigned int)(address-base)) {
        ++osd_invalid;
        if(!osd_reported) {log_event("OSD_REJECT framebuffer outside GE VRAM\n");osd_reported=1;}
        return 0;
    }
    /* Samples exclude the overlay and don't mistake opaque black's alpha for
     * gameplay. No inference about Sony screen mode is made. */
    for(j=0;j<12;++j) {
        unsigned int p=(32U+j*19U)*(unsigned int)stride+32U+j*31U;
        uint32_t colour=format==3?((volatile uint32_t *)framebuffer)[p]:((volatile uint16_t *)framebuffer)[p];
        if(colour&(format==3?0xFFFFFFU:(format==1?0x7FFFU:(format==2?0xFFFU:0xFFFFU)))) ++nonblack;
    }
    if(!nonblack && !osd_force) return 0;
    if(draw && osd_layer.surfaces[0].active && osd_layer.surfaces[1].active &&
       osd_layer.surfaces[0].framebuffer!=framebuffer && osd_layer.surfaces[1].framebuffer!=framebuffer) osd_cleanup();
    if(draw && pw_osd_present(&osd_layer,framebuffer,stride,format,osd_message)) {
        ++osd_draw_count;++osd_notification_draws;
        sceKernelDcacheWritebackInvalidateRange(framebuffer,(unsigned int)stride*19U*(format==3?4U:2U));
        if(!osd_reported) {log_event("OSD_DRAW stride=%d format=%d\n",stride,format);osd_reported=1;}
    }
    return 1;
}
static void osd_tick(void) {
    unsigned int now=sceKernelGetSystemTimeLow(),elapsed;
    if(!osd_message && osd_reminder && (int32_t)(now-osd_reminder)>=0) {
        osd_reminder=0;osd_show(runtime_label);
        /* show() reads a later clock value. Comparing the stale earlier now
           against it as unsigned elapsed time falsely timed out the reminder. */
        now=sceKernelGetSystemTimeLow();
    }
    if(osd_bridge_disabled) {osd_message=0;osd_reminder=0;return;}
    if(!osd_message) return;
    if((int32_t)(now-osd_queued)>30000000) {
        log_event("OSD_EXPIRED age_ms=%u notification_draws=%u remaining_ms=%u\n",(now-osd_queued)/1000U,osd_notification_draws,osd_remaining/1000U);
        if(!osd_notification_draws) failure_log(9,"OSD notification never drawn within readiness window");
        osd_cleanup();osd_message=0;return;
    }
    if(!osd_frame(PSP_DISPLAY_SETBUF_IMMEDIATE,0)) {osd_last=0;osd_ready_since=0;return;}
    if(!osd_ready_since) osd_ready_since=now;
    /* Require a non-black display for 200 ms before spending the duration. */
    if(now-osd_ready_since<200000U) return;
    elapsed=osd_last?now-osd_last:0;osd_last=now;
    if(elapsed>=osd_remaining) {log_event("OSD_COMPLETE notification_draws=%u\n",osd_notification_draws);osd_cleanup();osd_message=0;return;}
    osd_remaining-=elapsed;
    osd_frame(PSP_DISPLAY_SETBUF_IMMEDIATE,1);
    osd_frame(PSP_DISPLAY_SETBUF_NEXTFRAME,1);
}

static void log_character(void *context, int c) {
    (void)context;
    if (c>=0 && c<=255) {
        if (log_used<sizeof(log_buffer)-(capture_finalizing?0U:512U)) log_buffer[log_used++]=(char)c;
        else ++log_dropped;
    }
}
static void log_event(const char *format, ...) {
    char prefix[40]; unsigned int i; va_list ap;
    /* Keep bounded initialization/event evidence even with verbose capture OFF.
       Only failures and explicit diagnostic stop cause filesystem writes. */
    snprintf(prefix,sizeof(prefix),"[%u ms] ",(sceKernelGetSystemTimeLow()-started)/1000U);
    for (i=0;prefix[i];++i) log_character(NULL,prefix[i]);
    va_start(ap,format); prnt(log_character,NULL,format,ap); va_end(ap);
}
static void native_discovery_log(void) {
    unsigned int i,j;SceModule *m=sceKernelFindModuleByName("pops");
    if(m)log_event("NATIVE_METADATA attribute=%X version=%02X.%02X gp=%08X segments=%u\n",
        m->attribute,m->version[1],m->version[0],(unsigned int)m->gp_value,m->nsegment);
    log_event("NATIVE_DISCOVERY scan=%u head256_crc=%08X entries=%u paired=%u exact=%u probes=%u bridge49FE=%u bridge4BCD=%u presentation_candidates=%u contexts=%u mode_matches=%u\n",
        native.scan_bytes,native.text_fingerprint,native.entry_candidates,native.projection_candidates,native.exact_contexts,native.probe_count,
        native.bridge_original,native.bridge_relocated,native.present_candidates,native.present_contexts,native.mode_candidates);
    if(m)for(i=0;i<m->nsegment && i<4;++i)
        log_event("NATIVE_SEGMENT index=%u address=%08X bytes=%X\n",i,(unsigned int)m->segmentaddr[i],(unsigned int)m->segmentsize[i]);
    if(native.supported)return;
    /* At most 2 x 96 bytes from validated executable ranges. These observations
       are never executable admission evidence by themselves. */
    for(i=0;i<native.probe_count && i<PW_GTE_PROBES;++i) {
        const PwGteProbe *probe=&native.probes[i];
        log_event("GTE_CANDIDATE index=%u offset=%X normalized_crc=%08X entry=%u/4 paired=%u (read-only; not admitted)\n",
            i,probe->offset,probe->crc,probe->entry_words,probe->paired_projection);
        for(j=0;j<3;++j) {
            const uint32_t *w=probe->words+j*8;
            log_event("GTE_WINDOW offset=%X words=%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X\n",
                probe->offset+(j==0?0:(j==1?0x138:0x388)),w[0],w[1],w[2],w[3],w[4],w[5],w[6],w[7]);
        }
    }
}
static SceUID report_open(const char *kind) {
    char path[160];unsigned int i;SceUID fd;
    for(i=0;i<32;++i) {
        snprintf(path,sizeof(path),"%s/%s-%.10s-%08X-%04X.log",directory,kind,
                 running_serial[0]?running_serial:"unknown",sceKernelGetSystemTimeLow(),++report_sequence);
        fd=sceIoOpen(path,PSP_O_WRONLY|PSP_O_CREAT|PSP_O_EXCL,0666);
        if(fd>=0) return fd;
        /* Retry only a name collision. Storage failure must not spin or recurse. */
        if((uint32_t)fd!=0x80010011U) return fd;
    }
    return -1;
}
static int report_room(void) {
    SceUID fd;SceIoDirent entry;unsigned int count=0;int n;
    if(report_quota_full || report_storage_failed) return 0;
    fd=sceIoDopen(directory);
    if(fd<0) {report_storage_failed=1;return 0;}
    for(;;) {
        unsigned int i;char prefix[9];size_t length;
        memset(&entry,0,sizeof(entry));n=sceIoDread(fd,&entry);
        if(n<=0) break;
        /* FAT names are case-insensitive. Count prior versions' automatic logs too. */
        for(i=0;i<8;++i) {char c=entry.d_name[i];prefix[i]=(c>='A'&&c<='Z')?(char)(c+32):c;if(!c)break;}
        prefix[i]=0;length=strlen(entry.d_name);
        if(!strncmp(prefix,"failure-",8) && length>=12 &&
           entry.d_name[length-4]=='.' && (entry.d_name[length-3]=='l'||entry.d_name[length-3]=='L') &&
           (entry.d_name[length-2]=='o'||entry.d_name[length-2]=='O') && (entry.d_name[length-1]=='g'||entry.d_name[length-1]=='G')) ++count;
        if(count>=options.failure_log_limit) {report_quota_full=1;break;}
    }
    if(sceIoDclose(fd)<0 || n<0) report_storage_failed=1;
    return !report_storage_failed && !report_quota_full;
}
static void failure_log(unsigned int kind,const char *reason) {
    SceUID fd;char header[3072];int n,ok;SceModule *m;unsigned int bytes;
    if(kind>=32) return;
    if(failure_seen&(1U<<kind)) {if(failure_suppressed!=~0U)++failure_suppressed;return;}
    failure_seen|=1U<<kind; /* One report per failure class per launch, not per poll. */
    if(!options.failure_logs || failure_count>=3 || !report_room()) {
        ++failure_suppressed;log_event("FAILURE_SUPPRESSED kind=%u reason=%s reports=%u quota=%d storage_error=%d\n",kind,reason,failure_count,report_quota_full,report_storage_failed);return;
    }
    m=sceKernelFindModuleByName("pops");
    n=snprintf(header,sizeof(header),
        "POPSWide 0.5.12 failure=%u reason=%s\nfw=%08X model=%d serial=%s storage=%s\n"
        "status=%s preference=%d effective=%d restart=%d community=%s\n"
        "probe hits=%u rtpt=%u rtps=%u accumulator_changed=%u predicted_clamp_changed=%u done=%u osd_bridge_disabled=%d\n"
        "sample0 hits=%u ir1=%08X q=%08X ofx=%08X out=%08X:%08X seq=%u\n"
        "sample1 hits=%u ir1=%08X q=%08X ofx=%08X out=%08X:%08X seq=%u\n"
        "native supported=%d installed=%d base=%08X text=%X gte=%X crc=%08X reason=%s\n"
        "module attr=%X version=%02X.%02X gp=%08X segments=%u text=%08X+%X generic_opt_in=%d\n"
        "presentation center=%d fit=%d admitted=%d offset=%d,%d fitted=%d reason=%s state=%u\n"
        "display origin=%u,%u range=%u..%u,%u..%u nominal=%ux%u rectangle=%d,%d..%d,%d\n"
        "osd attempts=%u draws=%u invalid=%u framebuffer=%08X stride=%u format=%u\n"
        "osd_notification draws=%u age_ms=%u remaining_ms=%u clip_target=%d,%d..%d,%d active=%d applied=%u constrained=%u\n"
        "startup stage=%s error=%08X plugin_dir=%s config_opened=%d disc_stage=%s disc_error=%08X\n"
        "disc_format=%s identity_prefix=%08X (prefix only; no decryption keys)\n"
        "failure_logs enabled=%d reports=%u suppressed=%u retained_limit=%u quota_full=%d storage_error=%d\n"
        "bounded_event_history dropped_bytes=%u (writes/readback do not prove visual compatibility)\n",
        kind,reason,runtime_fw,sceKernelGetModel(),running_serial,directory,runtime_label,preference,current_method,
        restart_required,community_reason,(unsigned int)pw_native_vertices(&native),native_probe_hits[0],native_probe_hits[1],native_probe_changed,native_probe_clamped,native_probe_done,osd_bridge_disabled,
        (unsigned int)native_probe_samples[0].hits,(unsigned int)native_probe_samples[0].ir1,(unsigned int)native_probe_samples[0].quotient,(unsigned int)native_probe_samples[0].ofx,(unsigned int)native_probe_samples[0].hi,(unsigned int)native_probe_samples[0].lo,(unsigned int)native_probe_samples[0].sequence,
        (unsigned int)native_probe_samples[1].hits,(unsigned int)native_probe_samples[1].ir1,(unsigned int)native_probe_samples[1].quotient,(unsigned int)native_probe_samples[1].ofx,(unsigned int)native_probe_samples[1].hi,(unsigned int)native_probe_samples[1].lo,(unsigned int)native_probe_samples[1].sequence,
        native.supported,native.installed,(unsigned int)native.base,(unsigned int)native.text_size,(unsigned int)native.gte_begin,(unsigned int)native.context_crc,
        native.reason?native.reason:"not prepared",m?m->attribute:0,m?m->version[1]:0,m?m->version[0]:0,m?(unsigned int)m->gp_value:0,m?m->nsegment:0,
        m?(unsigned int)m->text_addr:0,m?(unsigned int)m->text_size:0,options.generic,
        options.presentation_auto,options.presentation_fit,native.presentation,native.offset_x,native.offset,native.fitted,native.presentation_reason?native.presentation_reason:"not prepared",
        native.presentation_state,native.display[0],native.display[1],native.display[2],native.display[3],native.display[4],native.display[5],native.display[6],native.display[7],
        native.rectangle[0],native.rectangle[1],native.rectangle[2],native.rectangle[3],
        osd_attempts,osd_draw_count,osd_invalid,last_frame,last_stride,last_format,
        osd_notification_draws,osd_message?(sceKernelGetSystemTimeLow()-osd_queued)/1000U:0,osd_remaining/1000U,
        (int)native.clip[0],(int)native.clip[1],(int)native.clip[2],(int)native.clip[3],native.clip_active,(unsigned int)native.clip_applied,(unsigned int)native.clip_rejected,
        startup_stage,(unsigned int)startup_error,plugin_directory,config_opened,disc_stage,(unsigned int)disc_error,
        disc_format,disc_prefix,
        options.failure_logs,failure_count,failure_suppressed,options.failure_log_limit,report_quota_full,report_storage_failed,log_dropped);
    fd=report_open("failure");if(fd<0) {report_storage_failed=1;++failure_suppressed;return;}
    ++failure_count;
    if(n<0) n=0;
    if((unsigned int)n>=sizeof(header)) n=sizeof(header)-1;
    bytes=log_used;
    {unsigned int limit=(kind==0 || kind==28)?2048U:8192U;
     if((unsigned int)n>=limit)n=(int)limit;
     if(bytes>limit-(unsigned int)n)bytes=limit-(unsigned int)n;}
    ok=sceIoWrite(fd,header,(unsigned int)n)==n;
    if(ok && bytes) ok=sceIoWrite(fd,log_buffer,bytes)==(int)bytes;
    if(sceIoClose(fd)<0) ok=0;
    if(!ok)report_storage_failed=1; /* Preserve partial evidence, no automatic retries. */
}
/* Worker-only sampling and one report; never called by a rendering hook.
   Coordinates are pre-clamp accumulators. Changed output is NOT visible-output
   proof and cannot distinguish an unused downstream renderer from cropping. */
static void native_probe_tick(unsigned int now) {
    unsigned int i,owned;PwGteObservation sample;
    if(native.metrics!=2 || !native.installed || native_probe_done)return;
    if(now-native_probe_checked<250000U)return;
    native_probe_checked=now;
    owned=pw_native_hooks_owned(&native);
    for(i=0;i<2;++i) {
        if(pw_native_observe(&native,i,&sample)) {
            native_probe_hits[i]=sample.hits;
            if(!sample.hits)continue;
            int64_t original=(int64_t)(int32_t)sample.ir1*sample.quotient+(int32_t)sample.ofx;
            uint64_t modified=((uint64_t)sample.hi<<32)|sample.lo;
            if(modified!=(uint64_t)original) {
                int64_t wide=(int64_t)modified;
                int ox=(int)(original>=0?original/65536:-((-original+65535)/65536));
                int wx=(int)(wide>=0?wide/65536:-((-wide+65535)/65536));
                if(ox< -1024)ox=-1024;
                if(ox>1023)ox=1023;
                if(wx< -1024)wx=-1024;
                if(wx>1023)wx=1023;
                native_probe_changed=1;
                if(ox!=wx || !native_probe_clamped)native_probe_samples[i]=sample;
                if(ox!=wx)native_probe_clamped=1;
            }
            else if(!native_probe_samples[i].hits)native_probe_samples[i]=sample;
        }
    }
    if(now-native_probe_started<90000000U && owned)return;
    native_probe_done=1;pw_native_probe_stop(&native);
    log_event("GTE_EXECUTION interval_ms=%u hits=%u changed_sample=%u owned=%u result=%s (no visual proof)\n",
        (now-native_probe_started)/1000U,pw_native_vertices(&native),native_probe_changed,owned,
        !owned?"hook overwritten/bypassed":(!pw_native_vertices(&native)?"A installed but never reached":
        (native_probe_changed?"C accumulator changed; downstream/visible output unmeasured":"B reached; no changed sampled accumulator")));
    for(i=0;i<2;++i) {
        PwGteObservation *v=&native_probe_samples[i];
        log_event("GTE_SAMPLE path=%u hits=%u ir1=%08X quotient=%08X ofx=%08X accumulator=%08X:%08X sequence=%u (before Sony clamp/FIFO; inputs preserved)\n",
            i,v->hits,v->ir1,v->quotient,v->ofx,v->hi,v->lo,v->sequence);
    }
    failure_log(29,"one-shot bridge Generic execution summary; not a rendering compatibility verdict");
}
#ifdef POPSWIDE_HOST_TEST
unsigned int pw_test_emit_failures(unsigned int count) {
    unsigned int kind;failure_seen=failure_count=failure_suppressed=0;
    report_storage_failed=report_quota_full=0;options.failure_logs=1;options.failure_log_limit=32;
    strcpy(directory,"ms0:/seplugins/popswide");
    for(kind=0;kind<count;++kind) failure_log(kind,"bounded launch quota check");
    return (failure_count&255U)|((failure_suppressed&255U)<<8)|(report_storage_failed?0x10000U:0);
}
#endif
static int flush_log(void) {
    SceUID fd; int saved=0;
    if (capture_active || !log_used) return 0;
    fd=report_open("capture");
    if (fd>=0) { saved=sceIoWrite(fd,log_buffer,log_used)==(int)log_used; if(sceIoClose(fd)<0)saved=0; }
    log_used=0; /* Explicit stop or shutdown only; never a frame write. */
    return saved;
}
static void capture_begin(unsigned int fw,const char *serial,unsigned int range,
                          int selected,int requested,int active) {
    log_used=log_writes=log_dropped=0;
    run_count=guard_misses=condition_fails=restore_conflicts=guards_applied=0;
    capture_active=1;
    log_event("CAPTURE_BEGIN fw=%08X model=%d serial=%s candidates=%u selected=%d requested=%d applied=%d\n",
              fw,sceKernelGetModel(),serial,range,selected,requested,active);
    log_event("PREFERENCE value=%d storage=%s (-1=unset -2=damaged; damaged means OFF)\n",preference,directory);
    log_event("STATUS %s\n",runtime_label);
    log_event("FAILURE_REPORTS enabled=%d created=%u suppressed=%u launch_limit=3 bytes_limit=8192 retained_limit=%u quota_full=%d storage_error=%d\n",
              options.failure_logs,failure_count,failure_suppressed,options.failure_log_limit,report_quota_full,report_storage_failed);
    capture_vertices=pw_native_vertices(&native);capture_time=sceKernelGetSystemTimeLow();
    log_event("NATIVE supported=%d installed=%d base=%08X stub=%08X mode=%u method=%d saved=%d restart=%d reason=%s center_offset=%d\n",
              native.supported,native.installed,native.base,native.stub_address,pw_native_mode(&native),current_method,
              preference,restart_required,native.reason?native.reason:"disabled",native.offset);
    log_event("NATIVE_CONTEXT module_id=%u text_size=%X crc=%08X expected=%08X\n",native.module_id,native.text_size,native.context_crc,PW_GTE_CRC);
    log_event("INIT community=%s presentation=%s OSD attempts=%u draws=%u invalid=%u frame=%08X stride=%u format=%u\n",
              community_reason,native.presentation_reason?native.presentation_reason:"disabled",osd_attempts,osd_draw_count,osd_invalid,last_frame,last_stride,last_format);
    log_event("PRESENT center=%d fit=%d admitted=%d x=%d y=%d fitted=%d failed=%d\n",options.presentation_auto,options.presentation_fit,native.presentation,native.offset_x,native.offset,native.fitted,native.present_failed);
    log_event("PRESENT_CLIP target_inclusive=%d,%d..%d,%d active=%d applied=%u constrained=%u (not framebuffer pixel evidence)\n",(int)native.clip[0],(int)native.clip[1],(int)native.clip[2],(int)native.clip[3],native.clip_active,(unsigned int)native.clip_applied,(unsigned int)native.clip_rejected);
    if(options.generic || options.presentation_auto || options.presentation_fit) {
        SceModule *m=sceKernelFindModuleByName("pops");
        if(m) log_event("POPS_MODULE attr=%X version=%02X.%02X gp=%08X text=%08X+%X segments=%u\n",
                       m->attribute,m->version[1],m->version[0],m->gp_value,m->text_addr,m->text_size,m->nsegment);
    }
    if(native.presentation) {
        volatile uint16_t *gpu=(volatile uint16_t *)0x13610;
        volatile int16_t *v=(volatile int16_t *)0x041BBE00;
        log_event("SONY_DISPLAY range=%u..%u nominal=%ux%u rect_first=%d,%d..%d,%d center=%d (metadata, not safe crop bounds)\n",
                  gpu[4],gpu[5],gpu[6],gpu[7],v[2],v[3],v[7],v[8],native.offset);
    }
    { void *frame=0,*vram=sceGeEdramGetAddr();int stride=0,format=0;PwPictureBounds bounds;
      unsigned int size=sceGeEdramGetSize();uintptr_t at,base;unsigned int bytes;
      if(sceDisplayGetFrameBuf(&frame,&stride,&format,PSP_DISPLAY_SETBUF_IMMEDIATE)>=0 && frame && vram &&
         stride>=480 && stride<=1024 && format>=0 && format<=3) {
        at=(uintptr_t)frame&0x1FFFFFFFU;base=(uintptr_t)vram&0x1FFFFFFFU;
        bytes=(unsigned int)stride*272U*(format==3?4U:2U);
        if(size>=0x200000U && size<=0x400000U && at>=base && at-base<=size && bytes<=size-(unsigned int)(at-base) &&
           pw_picture_bounds(frame,stride,format,&bounds))
          log_event("PRESENTATION framebuffer=%08X stride=%d format=%d sampled_nonblack=%u,%u,%u,%u lit=%u/%u overlay_may_be_present=1 mode=unknown NOT_SAFE_CROP_BOUNDS\n",
                    (unsigned int)at,stride,format,bounds.left,bounds.top,bounds.right,bounds.bottom,bounds.lit,bounds.samples);
      }
    }
    if(selected) log_event("PATCH name=%s flags=%u codes=%u signatures=%u id=%02X%02X%02X%02X\n",
                           program.name,program.flags,program.count,program.signature_count,
                           program.id[0],program.id[1],program.id[2],program.id[3]);
    else if(!range) log_event("NO_PATCH serial=%s: no 16:9 program in database\n",serial);
    else log_event("NO_SELECTION manual=%u unrestorable=%u guard_missed=%u signature_missed=%u policy_gated=%u\n",
                   selection_stats.manual,selection_stats.unrestorable,selection_stats.guard_missed,
                   selection_stats.signature_missed,selection_stats.policy_gated);
}
static int capture_end(void) {
    capture_finalizing=1;
    log_event("NATIVE_END metrics=%d vertices=%u interval_us=%u center_offset=%d live_mode=%u (throughput only; NOT frame rate)\n",
              native.metrics,pw_native_vertices(&native)-capture_vertices,sceKernelGetSystemTimeLow()-capture_time,
              native.offset,pw_native_mode(&native));
    log_event("CAPTURE_END runs=%u guard_misses=%u already_applied=%u failed_conditions=%u restore_conflicts=%u suppressed_writes=%u dropped_bytes=%u\n",
              run_count,guard_misses,guards_applied,condition_fails,restore_conflicts,
              log_writes>16?log_writes-16:0,log_dropped);
    log_event("LIMITS PSP cache operations and PS1 RAM readback do not establish POPS translated-code execution or visual scene restoration\n");
    capture_active=0;
    capture_finalizing=0;
    return flush_log();
}
static char *trim(char *p) {
    char *end; while (*p==' ' || *p=='\t' || *p=='\r') ++p;
    end=p+strlen(p); while (end>p && (end[-1]==' ' || end[-1]=='\t' || end[-1]=='\r')) *--end=0;
    return p;
}
static int config(const char *location) {
    char path[128], text[1536], *cursor; int n; SceUID fd;
    memset(&options,0,sizeof(options)); options.enabled=1; options.automatic=1;
    options.failure_logs=1;options.failure_log_limit=32;options.generic_probe=1;options.generic=1;options.presentation_auto=options.presentation_fit=1;
    options.candidates=options.unconditional=options.osd=1;
    options.osd_startup=options.osd_toggle=1; options.osd_duration_ms=1500;
    snprintf(directory,sizeof(directory),"%s",location);
    snprintf(path,sizeof(path),"%s/popswide.ini",directory);
    startup_stage="configuration open";
    fd=sceIoOpen(path,PSP_O_RDONLY,0);startup_error=fd;
    if(fd<0)return (uint32_t)fd==0x80010002U?-1:0;
    config_opened=1;startup_stage="configuration read/parse";
    n=sceIoRead(fd,text,sizeof(text)-1); sceIoClose(fd);
    startup_error=n;
    if (n<=0 || n==(int)sizeof(text)-1) return 0;
    text[n]=0; cursor=text;
    if(n>=3 && !memcmp(cursor,"\xEF\xBB\xBF",3))cursor+=3;
    /* Respect an explicit logging opt-out even if another line is malformed. */
    {char *p=cursor;
     while(*p) {char line[96];char *end=strchr(p,'\n');size_t length=end?(size_t)(end-p):strlen(p);
       if(length<sizeof(line)) {char *key,*equals;memcpy(line,p,length);line[length]=0;key=trim(line);equals=strchr(key,'=');
         if(equals) {*equals++=0;if(!strcmp(trim(key),"failure_logs") && !strcmp(trim(equals),"0"))options.failure_logs=0;}}
       if(!end)break;
       p=end+1;
     }}
    while (*cursor) {
        char *end=strchr(cursor,'\n'), *line, *equals;
        if (end) *end=0;
        line=trim(cursor);
        if (*line && *line!='#' && *line!=';') {
            equals=strchr(line,'='); if (!equals) return 0;
            *equals++=0; line=trim(line); equals=trim(equals);
            if (!strcmp(line,"enabled")) options.enabled=!strcmp(equals,"1");
            else if (!strcmp(line,"automatic")) options.automatic=!strcmp(equals,"1");
            else if (!strcmp(line,"allow_guarded_candidates")) options.candidates=!strcmp(equals,"1");
            else if (!strcmp(line,"allow_unconditional")) options.unconditional=!strcmp(equals,"1");
            else if (!strcmp(line,"experimental")) options.experimental=!strcmp(equals,"1");
            else if (!strcmp(line,"generic")) options.generic=!strcmp(equals,"1");
            else if (!strcmp(line,"presentation_auto")) options.presentation_auto=!strcmp(equals,"1");
            else if (!strcmp(line,"presentation_fit")) options.presentation_fit=!strcmp(equals,"1");
            else if (!strcmp(line,"generic_probe")) options.generic_probe=!strcmp(equals,"1");
            else if (!strcmp(line,"generic_metrics")) options.generic_metrics=!strcmp(equals,"1");
            else if (!strcmp(line,"failure_logs")) options.failure_logs=!strcmp(equals,"1");
            else if (!strcmp(line,"failure_log_limit")) {
                unsigned int value=0;const char *p=equals;if(!*p)return 0;
                while(*p) {if(*p<'0'||*p>'9'||value>128)return 0;value=value*10U+(unsigned int)(*p++-'0');}
                if(!value||value>128)return 0;
                options.failure_log_limit=value;
            }
            else if (!strcmp(line,"experimental_choices")) {
                static const unsigned char empty_id[32]={0};
                if(strlen(equals)>=sizeof(options.experimental_choices) || pw_candidate_choice(equals,"XXXX-00000",empty_id)==-2) return 0;
                strcpy(options.experimental_choices,equals);
            }
            else if (!strcmp(line,"diagnostic")) options.diagnostic=!strcmp(equals,"1");
            else if (!strcmp(line,"osd")) options.osd=!strcmp(equals,"1");
            else if (!strcmp(line,"osd_startup")) options.osd_startup=!strcmp(equals,"1");
            else if (!strcmp(line,"osd_toggle")) options.osd_toggle=!strcmp(equals,"1");
            else if (!strcmp(line,"osd_duration_ms")) {
                unsigned int value=0;const char *p=equals;
                if(!*p) return 0;
                while(*p) {if(*p<'0'||*p>'9'||value>3000) return 0;value=value*10U+(unsigned int)(*p++-'0');}
                if(value<100 || value>3000) return 0;
                options.osd_duration_ms=value;
            }
            else if (!strcmp(line,"display_policy")) options.fullscreen=!strcmp(equals,"fullscreen_assumed");
            else if (!strcmp(line,"disabled_games")) {
                if (strlen(equals)>=sizeof(options.blacklist)) return 0;
                strcpy(options.blacklist,equals);
            } else return 0;
        }
        if (!end) break;
        cursor=end+1;
    }
    startup_stage="configuration ready";startup_error=0;return 1;
}
static int device(const char *p) {
    if(!p || !p[0] || !p[1] || !p[2] || !p[3] || !p[4])return 0;
    return (p[0]=='m'||p[0]=='M') && (p[1]=='s'||p[1]=='S') && p[2]=='0' && p[3]==':' && (p[4]=='/'||p[4]=='\\')?1:
           ((p[0]=='e'||p[0]=='E') && (p[1]=='f'||p[1]=='F') && p[2]=='0' && p[3]==':' && (p[4]=='/'||p[4]=='\\')?2:0);
}
static void plugin_location(SceSize size,const void *args) {
    char path[160],*last;size_t n;unsigned int i;
    plugin_directory[0]=0;
    if(!args || !size || size>sizeof(path))return;
    if(!memchr(args,0,size))return;
    n=strlen((const char *)args);if(n<9 || n>=sizeof(path))return;
    memcpy(path,args,n+1);if(!device(path))return;
    for(i=0;i<n;++i) {
        if((unsigned char)path[i]<32 || (i!=3 && path[i]==':'))return;
        if(path[i]=='\\')path[i]='/';
        if(path[i]>='A'&&path[i]<='Z')path[i]=(char)(path[i]+32);
    }
    if(strstr(path,"/../") || strstr(path,"/./") || strstr(path,"//") || strcmp(path+n-4,".prx"))return;
    last=strrchr(path,'/');if(!last || (size_t)(last-path)>=sizeof(plugin_directory))return;
    *last=0;strcpy(plugin_directory,path);
}
static int discover_config(const char *launch) {
    char canonical[80];int root,result;
    config_opened=0;
    if(plugin_directory[0]) {
        result=config(plugin_directory);if(result>=0)return result;
        root=device(plugin_directory);
    } else root=device(launch);
    snprintf(canonical,sizeof(canonical),"%s/seplugins/popswide",root==2?"ef0:":"ms0:");
    if(strcmp(canonical,plugin_directory)) {result=config(canonical);if(result>=0)return result;}
    /* Known storage never silently borrows the other installation's OFF journal.
       With neither loader path nor launch root, probe the two PSP aliases only. */
    if(!root) {result=config("ef0:/seplugins/popswide");if(result>=0)return result;}
    if(plugin_directory[0])snprintf(directory,sizeof(directory),"%s",plugin_directory);
    else snprintf(directory,sizeof(directory),"%s",canonical);
    return 0;
}
static int blacklisted(const char *serial) {
    char copy[512], *p, *end;
    strcpy(copy,options.blacklist); p=copy;
    do { end=strchr(p,','); if (end) *end=0; if (!strcmp(trim(p),serial)) return 1; if (end) p=end+1; } while (end);
    return 0;
}
static int preference_read(void *context,uint32_t at,void *out,unsigned int n) {
    SceUID fd=*(SceUID *)context;
    if(sceIoLseek(fd,at,PSP_SEEK_SET)!=(SceOff)at) return -1;
    return sceIoRead(fd,out,n);
}
static int preference_write(void *context,uint32_t at,const void *in,unsigned int n) {
    SceUID fd=*(SceUID *)context;
    if(sceIoLseek(fd,at,PSP_SEEK_SET)!=(SceOff)at) return -1;
    return sceIoWrite(fd,in,n);
}
static int preference_file(const char *serial,int save,int value) {
    char path[120];SceUID fd;SceOff length;PwPreferences p;int result;
    snprintf(path,sizeof(path),"%s/preferences.dat",directory);
    fd=sceIoOpen(path,save?(PSP_O_RDWR|PSP_O_CREAT):PSP_O_RDONLY,0666);
    if(fd<0) return !save && (uint32_t)fd==0x80010002U?PW_PREF_UNSET:PW_PREF_DAMAGED;
    length=sceIoLseek(fd,0,2);
    if(length<0 || length>PW_PREF_LIMIT || (!save && !length)) {sceIoClose(fd);return PW_PREF_DAMAGED;}
    p=(PwPreferences){&fd,(uint32_t)length,preference_read,preference_write};
    result=save?pw_preferences_save(&p,serial,value):pw_preferences_load(&p,serial);
    if(sceIoClose(fd)<0) return PW_PREF_DAMAGED;
    return result;
}
static unsigned int read_u32(const unsigned char *p) { return p[0]|(unsigned int)p[1]<<8|(unsigned int)p[2]<<16|(unsigned int)p[3]<<24; }
static int disc_read_at(SceUID fd,SceOff at,SceOff size,void *out,unsigned int bytes,const char *stage) {
    SceOff result;int n;disc_stage=stage;
    if(at<0 || size<(SceOff)bytes || at>size-(SceOff)bytes) {disc_error=-1;disc_format="truncated/out-of-range PBP";return 0;}
    result=sceIoLseek(fd,at,PSP_SEEK_SET);disc_error=(int)result;if(result!=at)return 0;
    n=sceIoRead(fd,out,bytes);disc_error=n;return n==(int)bytes;
}
/* Identity comes from the disc container, never PARAM.SFO or a directory.
   PSN PGD encryption and active-disc ambiguity stay independent of Generic. */
static int disc_serial(const char *filename,char *serial) {
    unsigned char h[40], magic[16], id[20];unsigned int psar,i,count=0,relative=0;int valid=0;const char *verified_format;
    SceUID fd;SceOff size,base;disc_prefix=0;disc_format="unreadable";
    disc_stage="open";fd=sceIoOpen(filename,PSP_O_RDONLY,0);disc_error=fd;if(fd<0)return 0;
    disc_stage="PBP size";size=sceIoLseek(fd,0,PSP_SEEK_END);disc_error=(int)size;if(size<40)goto done;
    if(!disc_read_at(fd,0,size,h,40,"PBP header") || memcmp(h,"\0PBP",4))goto done;
    psar=read_u32(h+36);if(psar<40) {disc_stage="PSAR format";disc_format="invalid PSAR offset";goto done;}
    if(!disc_read_at(fd,psar,size,magic,16,"PSAR magic read"))goto done;
    base=psar;disc_stage="PSAR format";disc_format="unsupported PSAR format";
    if(!memcmp(magic,"PSTITLEIMG000000",16)) {
        if(!disc_read_at(fd,(SceOff)psar+0x200,size,id,20,"disc table read"))goto done;
        disc_prefix=read_u32(id);disc_stage="PSAR format";
        if(disc_prefix==0x44475000U) {disc_format="PSTITLEIMG encrypted PGD disc table";goto done;}
        for(i=0;i<5;++i)if(read_u32(id+i*4)) {relative=read_u32(id+i*4);++count;}
        if(count!=1) {disc_format=count?"PSTITLEIMG multiple discs; active identity unverified":"PSTITLEIMG empty disc table";goto done;}
        if(relative<0x400 || (relative&3)) {disc_format="PSTITLEIMG invalid disc offset";goto done;}
        base=(SceOff)psar+relative;
        if(!disc_read_at(fd,base,size,magic,16,"embedded PSISOIMG header"))goto done;
        disc_stage="PSAR format";if(memcmp(magic,"PSISOIMG0000",12)) {disc_format="PSTITLEIMG invalid disc header";goto done;}
        disc_format="PSTITLEIMG single-disc plaintext";
    } else if(!memcmp(magic,"PSISOIMG0000",12))disc_format="PSISOIMG plaintext";
    else goto done;
    if(!disc_read_at(fd,base+0x400,size,id,16,"disc ID read"))goto done;
    disc_prefix=read_u32(id);
    if(disc_prefix==0x44475000U) {disc_stage="disc ID format";disc_format="PSISOIMG encrypted PGD identity";goto done;}
    verified_format=disc_format;disc_format="PSISOIMG unrecognized plaintext identity";
    disc_stage="disc ID format";if(id[0]!='_' || id[5]!='_')goto done;
    for(i=0;i<4;++i) { if(id[i+1]<'A'||id[i+1]>'Z') goto done; serial[i]=(char)id[i+1]; }
    serial[4]='-';
    for(i=0;i<5;++i) { if(id[i+6]<'0'||id[i+6]>'9') goto done; serial[i+5]=(char)id[i+6]; }
    serial[10]=0;valid=1;disc_format=verified_format;disc_stage="independent disc ID verified";disc_error=0;
done: sceIoClose(fd); return valid;
}
/* Loader identity is a preference key only. It never authorizes community RAM
   writes when the independent embedded-disc identity cannot be established. */
static int loader_serial(const SceGameInfo *game,char *serial) {
    unsigned int i;
    if(!game) return 0;
    for(i=0;i<4;++i) {if(game->title_id[i]<'A'||game->title_id[i]>'Z') return 0;serial[i]=game->title_id[i];}
    serial[4]='-';
    for(i=0;i<5;++i) {if(game->title_id[i+4]<'0'||game->title_id[i+4]>'9')return 0;serial[i+5]=game->title_id[i+4];}
    serial[10]=0;return game->title_id[9]==0;
}
static int db_read(void *context,uint32_t at,void *out,unsigned int size) {
    SceUID fd=*(SceUID *)context;
    if(sceIoLseek(fd,at,PSP_SEEK_SET)!=(SceOff)at) return -1;
    return sceIoRead(fd,out,size);
}
static int open_index(const char *serial,uint32_t *first,uint32_t *end,const char *name) {
    char path[128]; unsigned char h[32];
    snprintf(path,sizeof(path),"%s/%s",directory,name);
    db_fd=sceIoOpen(path,PSP_O_RDONLY,0);
    if(db_fd<0) return (uint32_t)db_fd==0x80010002U?-2:-1; /* Optional personal DB may be absent. */
    if(sceIoRead(db_fd,h,32)!=32) return -1;
    index_file.context=&db_fd; index_file.read=db_read; index_file.size=read_u32(h+12);
    /* Validate actual physical length, including no trailing bytes. */
    if(sceIoLseek(db_fd,0,2)!=(SceOff)index_file.size || pw_index_open(&index_file)) return -1;
    return pw_index_range(&index_file,serial,first,end);
}
static uint32_t bus_read(void *context,uint32_t at,unsigned int width) {
    uintptr_t address=(uintptr_t)context+at;
    if(width==1) return *(volatile unsigned char *)address;
    if(width==2) return *(volatile unsigned short *)address;
    return *(volatile unsigned int *)address;
}
static void bus_write(void *context,uint32_t at,unsigned int width,uint32_t value) {
    uintptr_t address=(uintptr_t)context+at; uint32_t before=bus_read(context,at,width);
    if(width==1) *(volatile unsigned char *)address=(unsigned char)value;
    else if(width==2) *(volatile unsigned short *)address=(unsigned short)value;
    else *(volatile unsigned int *)address=value;
    sceKernelDcacheWritebackInvalidateRange((void *)address,width);
    sceKernelIcacheInvalidateRange((void *)address,width);
    if(log_writes++<16) log_event("WRITE ps1=%06X width=%u before=%08X after=%08X readback=%08X\n",
                                  at,width,before,value,bus_read(context,at,width));
}
typedef enum { ST_NONE,ST_PENDING,ST_OFF,ST_ON,ST_BLOCKED,ST_REVISION,ST_UNSUPPORTED,ST_FAILED } RuntimeState;
static RuntimeState state;
static uint32_t eligible[128];
static unsigned int eligible_count,selection_attempts;
static void status(RuntimeState next,int feedback) {
    const char *message;int transitioned=state!=next;
    state=next;
    switch(next) {
        case ST_NONE: message="POPSWIDE: NO PATCH FOUND";break;
        case ST_PENDING: message="POPSWIDE: WAITING FOR MATCH";break;
        case ST_OFF: message=session_wrote_patch?(preference==0?"POPSWIDE: OFF SAVED - RESTART MAY BE NEEDED":"POPSWIDE: PATCH OFF - RESTART MAY BE NEEDED"):(experimental_manual?"POPSWIDE: EXPERIMENTAL MANUAL START":(preference==0?"POPSWIDE: PATCH OFF - SAVED":
                             (preference==PW_PREF_DAMAGED?"POPSWIDE: PREFERENCE ERROR - OFF":"POPSWIDE: PATCH OFF")));break;
        case ST_ON: message=experimental_database?"POPSWIDE: EXPERIMENTAL PATCH ON":(preference==1?"POPSWIDE: PATCH ON - SAVED":"POPSWIDE: PATCH ON");break;
        case ST_REVISION: message="POPSWIDE: PATCH NOT MATCHED";break;
        case ST_UNSUPPORTED: message="POPSWIDE: UNSUPPORTED PATCH";break;
        case ST_FAILED: message="POPSWIDE: PATCH FAILED";break;
        default: message="POPSWIDE: COMMUNITY BLOCKED";break;
    }
    if(options.generic) {
        if(restart_required) message=saved_method==PW_PREF_OFF?"POPSWIDE: OFF SAVED - RESTART REQUIRED":
            (saved_method==PW_PREF_GENERIC?"POPSWIDE: GENERIC SAVED - RESTART REQUIRED":"POPSWIDE: COMMUNITY SAVED - RESTART REQUIRED");
        else if(current_method==PW_PREF_GENERIC) message=preference==PW_PREF_COMMUNITY?
            "POPSWIDE: GENERIC - COMMUNITY UNAVAILABLE":"POPSWIDE: WIDESCREEN GENERIC";
        else if(next==ST_ON) message=experimental_database?"POPSWIDE: EXPERIMENTAL MEMORY PATCH":(preference==PW_PREF_GENERIC?
            "POPSWIDE: COMMUNITY - GENERIC UNAVAILABLE":"POPSWIDE: WIDESCREEN COMMUNITY");
        else if(next==ST_OFF && preference==PW_PREF_OFF) message="POPSWIDE: WIDESCREEN OFF - SAVED";
        else if(!native.supported && (next==ST_NONE || next==ST_UNSUPPORTED)) message="POPSWIDE: GENERIC UNSUPPORTED";
    }
    if(!restart_required && current_method==PW_PREF_COMMUNITY && preference==PW_PREF_GENERIC)
        message="POPSWIDE: COMMUNITY - GENERIC UNAVAILABLE";
    if(next==ST_NONE && !current_method && preference>=PW_PREF_COMMUNITY)
        message=preference==PW_PREF_GENERIC?"POPSWIDE: GENERIC UNAVAILABLE - ORIGINAL":"POPSWIDE: COMMUNITY UNAVAILABLE - ORIGINAL";
    if(options.generic && !restart_required && !current_method && preference==PW_PREF_GENERIC)
        message="POPSWIDE: GENERIC REQUESTED - UNAVAILABLE";
    if(!restart_required && !current_method && preference==PW_PREF_OFF)
        message="POPSWIDE: WIDESCREEN OFF - SAVED";
    if(!restart_required && !current_method && preference==PW_PREF_DAMAGED)
        message="POPSWIDE: PREFERENCE ERROR - OFF";
    runtime_label=message;
    if(transitioned) log_event("STATE %s preference=%d\n",message,preference);
    if(next==ST_BLOCKED || next==ST_REVISION || next==ST_UNSUPPORTED || next==ST_FAILED)
        failure_log(16U+(unsigned int)next,community_reason);
    if(feedback) osd_show(message);
}
static int start_generic(int feedback) {
    if(!options.generic || restart_required || session_wrote_patch) return 0;
    if(!native.supported) {failure_log(2,native.reason?native.reason:"unrecognized Generic execution context");return 0;}
    if(!pw_native_install(&native,(options.generic_probe && options.failure_logs && !native.presentation && native.bridge_relocated)?2:options.generic_metrics)) {
        native.supported=0;log_event("GENERIC_REJECT %s\n",native.reason);
        failure_log(3,native.reason);
        if(feedback) osd_show("POPSWIDE: GENERIC UNSUPPORTED");
        return 0;
    }
    current_method=PW_PREF_GENERIC;
    native_probe_started=sceKernelGetSystemTimeLow();
    log_event("GENERIC_INSTALLED base=%08X stub=%08X user_execution_check=passed metrics=%d\n",native.base,native.stub_address,native.metrics);
    status(ST_ON,feedback);return 1;
}
/* Inspect structure once. Do not reread permanently blocked records each poll.
 * Never bypass a source original-value guard using an unguarded alternative. */
static int prepare_programs(uint32_t first,uint32_t end) {
    uint32_t i;unsigned int has_guard=0;
    eligible_count=0;memset(&selection_stats,0,sizeof(selection_stats));
    for(i=first;i<end;++i) {
        if(pw_index_load(&index_file,i,&candidate)) return -1;
        if(experimental_database && ((candidate.flags!=3 && candidate.flags!=7 && candidate.flags!=15) || candidate.signature_count<2)) return -1;
        if(!experimental_database && (candidate.flags&PW_IX_ALTERNATIVE)) return -1;
        if(!(candidate.flags&PW_IX_MANUAL) && (candidate.flags&PW_IX_GUARDED)) has_guard=1;
    }
    for(i=first;i<end;++i) {
        if(pw_index_load(&index_file,i,&candidate)) return -1;
        if(experimental_database) {
            int choice=pw_candidate_choice(options.experimental_choices,running_serial,candidate.id);
            if(choice==-2) return -1;
            if(choice==-1 || (!choice && (candidate.flags&PW_IX_ALTERNATIVE))) continue;
            if(candidate.flags&PW_IX_MANUAL) experimental_manual=1;
        }
        if((candidate.flags&PW_IX_MANUAL) && !experimental_database) {++selection_stats.manual;continue;}
        if(candidate.flags&PW_IX_GUARDED) {
            if(!(candidate.flags&PW_IX_VALIDATED) && !options.candidates) {++selection_stats.policy_gated;continue;}
        } else {
            if(!pw_direct_shape(candidate.codes,candidate.count)) {++selection_stats.unrestorable;continue;}
            if(has_guard || !options.unconditional) {++selection_stats.policy_gated;continue;}
        }
        eligible[eligible_count++]=i;
    }
    return 0;
}
static int select_program(const PwBus *bus) {
    unsigned int i,best=0,matches=0;
    selection_stats.guard_missed=selection_stats.signature_missed=0;
    for(i=0;i<eligible_count;++i) {
        unsigned int rank;
        if(pw_index_load(&index_file,eligible[i],&candidate)) return -1;
        if(!pw_program_signatures(bus,&candidate)) {++selection_stats.signature_missed;continue;}
        if(candidate.flags&PW_IX_GUARDED) {
            if(!pw_vm_probe(bus,candidate.codes,candidate.count)) {++selection_stats.guard_missed;continue;}
            rank=candidate.flags&PW_IX_VALIDATED?3:2;
        } else {
            if(pw_direct_ready(bus,candidate.codes,candidate.count)!=2) {++selection_stats.guard_missed;continue;}
            rank=1;
        }
        if(rank>best) {best=rank;matches=0;}
        if(rank==best) {
            if(!matches || memcmp(program.id,candidate.id,32)) ++matches;
            program=candidate;
        }
    }
    return matches==1?(int)best:(matches>1?-2:0);
}
static uint32_t readiness_fingerprint(const PwBus *bus) {
    uint32_t hash=2166136261U;unsigned int i;
    for(i=0;i<program.count;++i) {
        uint32_t at=program.codes[i].word&0xFFFFFFU;
        if(program.codes[i].word) {hash^=bus->read(bus->context,at&~3U,4);hash*=16777619U;}
    }
    return hash;
}
static int worker_main(SceSize args,void *argp) {
    const char *filename=sceKernelInitFileName();char serial[11]={0},embedded[11],compact[10];
    SceGameInfo *game;PspSysmemPartitionInfo part;unsigned int fw,i,changed=0;
    unsigned int held_since=0,stable=0,next_selection=0,last_poll=0,last_run=0,restore_tries=0;
    uint32_t first=0,end=0,fingerprint=0;int requested=0,selected=0,result,last=999,latched=0,pressed=0;
    int active=0,confidence=0,attempts_exhausted=0,restore_pending=0,blacklist=0,context_lost=0,activation_feedback;
    unsigned int pending_since=0;int platform_ok=1,identity_ok=1,identity_issue=0;
    PwBus bus={(void *)RAM_BASE,RAM_SIZE,bus_read,bus_write};
    (void)args;(void)argp;
    state=ST_PENDING;eligible_count=selection_attempts=0;preference=PW_PREF_UNSET;
    if(!filename) filename="";
    fw=runtime_fw=(unsigned int)sceKernelDevkitVersion();
    if(!discover_config(filename)) {
        log_event("STARTUP configuration failed stage=%s error=%08X plugin=%s launch=%.160s\n",startup_stage,(unsigned int)startup_error,plugin_directory,filename);
        failure_log(0,"startup configuration unavailable; no rendering initialization attempted");return 0;
    }
    log_event("STARTUP worker active config=%s plugin=%s\n",directory,plugin_directory);
    startup_stage="worker active";startup_error=0;
    capture_active=options.diagnostic;
    activation_feedback=options.osd_startup;
    log_event("POPSWide 0.5.12 unified fw=%08X model=%d launch=%.180s\n",fw,sceKernelGetModel(),filename);
    if(!options.enabled || !options.fullscreen) {log_event("DISABLED config/display policy\n");goto done;}
    for(i=0;i<200 && running;++i) {
        game=sceKernelGetGameInfo();
        if(sceKernelFindModuleByName("pops") && game && game->title_id[0]) break;
        sceKernelDelayThread(100000);
    }
    game=sceKernelGetGameInfo();
    log_event("MODULES pops=%d scePops_Manager=%d PROPopcornManager=%d SystemControl=%d popsloader=%d popscore=%d title=%.16s\n",
              sceKernelFindModuleByName("pops")!=NULL,sceKernelFindModuleByName("scePops_Manager")!=NULL,
              sceKernelFindModuleByName("PROPopcornManager")!=NULL,sceKernelFindModuleByName("SystemControl")!=NULL,
              sceKernelFindModuleByName("popsloader")!=NULL,sceKernelFindModuleByName("popscore")!=NULL,game?game->title_id:"");
    log_event("ENV EPI_Popcorn=%d Adrenaline_Popcorn=%d (observation only; capability signatures decide hooks)\n",
              sceKernelFindModuleByName("EPI-PopcornManager")!=NULL,sceKernelFindModuleByName("PopcornManager")!=NULL);
    if(!sceKernelFindModuleByName("pops") || (fw!=0x06060010U && fw!=0x06060110U) ||
       sceKernelFindModuleByName("POPSWideLab") || sceKernelFindModuleByName("POPSWideNext")) {
        log_event("REJECT default POPS 6.60/6.61 and single unified module required\n");
        platform_ok=0;community_reason="default POPS 6.60/6.61 and single unified module required";
        native.reason=community_reason;failure_log(1,community_reason);
    }
    {int disc_ok=0;
     for(i=0;i<3 && running;++i) {
        if(disc_serial(filename,embedded)) {disc_ok=1;break;}
        log_event("DISC_ID attempt=%u stage=%s result=%08X format=%s prefix=%08X\n",i+1,disc_stage,(unsigned int)disc_error,disc_format,disc_prefix);
        if(!strcmp(disc_stage,"PSAR format") || !strcmp(disc_stage,"disc ID format"))break;
        if(i<2)sceKernelDelayThread(150000);
     }
    if(!loader_serial(game,serial)) {
        if(disc_ok) {memcpy(serial,embedded,11);log_event("IDENTITY independent disc key; loader title unavailable\n");}
        else {identity_ok=0;identity_issue=1;community_reason="loader and embedded identity unavailable; no safe preference key";serial[0]=0;}
    }
    else if(!disc_ok) {
        identity_ok=0;identity_issue=2;community_reason="embedded disc identity unavailable; see disc read stage; loader key is preferences-only";
        if(strstr(disc_format,"encrypted PGD"))community_reason="encrypted PGD disc identity unverified; Generic independent";
        log_event("REJECT community identity unavailable stage=%s result=%08X; generic independent\n",disc_stage,(unsigned int)disc_error);
    } else {
        memcpy(compact,embedded,4);memcpy(compact+4,embedded+5,6);
        if(strncmp(compact,game->title_id,10)) {
            identity_ok=0;identity_issue=3;community_reason="loader/embedded disc serial disagree";
            log_event("REJECT loader/embedded disc serial disagree\n");
        }
    }}
    memcpy(running_serial,serial,11);
    if(identity_issue==1 || identity_issue==3) failure_log(5,community_reason);
    else if(identity_issue==2) log_event("CAPABILITY community_identity=unavailable; Generic remains independent\n");
    /* Preferences are loaded before any selection or PS1 write. */
    preference=serial[0]?preference_file(serial,0,0):PW_PREF_DAMAGED;blacklist=blacklisted(serial);
    if(preference==PW_PREF_DAMAGED) failure_log(6,"preference journal unreadable/damaged or identity absent; fail OFF");
    requested=!blacklist && (preference>0 || (preference==PW_PREF_UNSET && options.automatic));
    log_event("PREFERENCE serial=%s value=%d requested=%d blacklist=%d storage=%s\n",serial,preference,requested,blacklist,directory);
    if(platform_ok && (options.generic || options.presentation_auto || options.presentation_fit)) {
        pw_native_prepare(&native,fw);
        log_event("NATIVE_AUDIT supported=%d presentation=%d base=%08X text=%X gte=%X crc=%08X reason=%s\n",native.supported,native.presentation,native.base,native.text_size,native.gte_begin,native.context_crc,native.reason);
        native_discovery_log();
        /* A relocated Vita bridge without the PSP GE presentation context has
           a separate output surface. Do not write an unverified address or
           spend notification timers on an independently unavailable backend. */
        if(native.bridge_relocated && !native.presentation && !native.present_candidates) {
            osd_bridge_disabled=1;
            log_event("OSD_CAPABILITY unavailable: Vita bridge output is not the PSP GE overlay; file diagnostics remain active\n");
        }
        if(!native.presentation) log_event("CAPABILITY presentation=unavailable reason=%s; rendering independent\n",native.presentation_reason?native.presentation_reason:"not recognized");
    }
    /* A dormant loader is not an alternate emulator. For an active alternate
       core, establish the known execution context before using its RAM map. */
    if(sceKernelFindModuleByName("popscore") && !native.supported) {
        identity_ok=0;identity_issue=4;community_reason="alternate POPS core RAM layout not verified";
        log_event("CAPABILITY community unavailable: %s\n",community_reason);
    }
    result=identity_ok && platform_ok?open_index(serial,&first,&end,"patches.pwix"):0;
    /* Explicit opt-in only; any stable catalog entry takes precedence, even
       when it fails live matching. Experimental data never replaces it. */
    if(identity_ok && platform_ok && result>=0 && first==end && options.experimental) {
        if(db_fd>=0) {sceIoClose(db_fd);db_fd=-1;}
        experimental_database=1;
        result=open_index(serial,&first,&end,"experimental.pwix");
        log_event("TIER experimental=1 index_result=%d records=%u\n",result,end-first);
    }
    if(result==-2 && !experimental_database) {
        log_event("NO_COMMUNITY_DATABASE optional=1 generic=%d\n",native.supported);
        community_reason="community database not installed; Generic remains available";
        first=end=0;eligible_count=0;
    } else if(result<0 || end-first>128) {log_event("REJECT index result=%d records=%u\n",result,end-first);
        community_reason="patch database missing/corrupt or excessive candidate count";failure_log(7,community_reason);
        first=end=0;eligible_count=0;
    }
    if(prepare_programs(first,end)<0) {log_event("REJECT corrupt record\n");
        community_reason="corrupt patch program";failure_log(7,community_reason);
        first=end=0;eligible_count=0;experimental_manual=0;
    }
    if(eligible_count) community_reason="structurally eligible; awaiting independent memory checks";
    if(experimental_manual) {requested=0;log_event("TIER manual_start=1 saved_ON_is_intent no boot writes; explicit session ON required\n");}
    memset(&part,0,sizeof(part));part.size=sizeof(part);
    if(sceKernelQueryMemoryPartitionInfo(2,&part)<0 || RAM_BASE<part.startaddr || part.memsize<RAM_SIZE ||
       RAM_BASE-part.startaddr>part.memsize-RAM_SIZE) {log_event("REJECT RAM window outside partition\n");
        eligible_count=0;community_reason="PS1 RAM window outside user partition";failure_log(8,community_reason);}
    log_event("IDENTITY serial=%s candidates=%u eligible=%u RAM=%08X partition=%08X+%08X\n",serial,end-first,eligible_count,RAM_BASE,part.startaddr,part.memsize);
    log_event("POLICY guarded=%d direct_instruction_subset=%d display=fullscreen_assumed mode=unknown\n",options.candidates,options.unconditional);
    if(experimental_manual && options.generic && !blacklist &&
       (preference==PW_PREF_GENERIC || preference==PW_PREF_LEGACY_ON || (preference==PW_PREF_UNSET && options.automatic))) {
        /* Generic is independent of the deliberately manual experimental program. */
        start_generic(options.osd_startup);
    }
    if(requested && !experimental_manual && ((preference==PW_PREF_GENERIC && options.generic) || !eligible_count)) {
        if(start_generic(options.osd_startup)) requested=0;
    }
    if(!platform_ok || (!identity_ok && identity_issue!=2)) {status(ST_BLOCKED,options.osd_startup);}
    else if(identity_issue==2) {status(ST_NONE,options.osd_startup);} /* Expected optional community identity limitation. */
    else if(first==end) {log_event("NO_PATCH serial=%s: no 16:9 program in database\n",serial);status(ST_NONE,options.osd_startup);}
    else if(blacklist) {log_event("DISABLED per-game %s\n",serial);status(ST_OFF,options.osd_startup);}
    else if(!eligible_count) {log_event("BLOCKED manual=%u unsupported_shape=%u policy_gated=%u\n",selection_stats.manual,selection_stats.unrestorable,selection_stats.policy_gated);
        community_reason=selection_stats.unrestorable?"unsupported community instruction/restore shape":
            (selection_stats.policy_gated?"community program gated by INI eligibility policy":"manual-only community program");
        status(selection_stats.unrestorable?ST_UNSUPPORTED:ST_BLOCKED,options.osd_startup);}
    else status(requested?ST_PENDING:ST_OFF,options.osd_startup);
    if(current_method==PW_PREF_GENERIC) status(ST_ON,options.osd_startup);
    if(options.osd && options.osd_startup) osd_reminder=sceKernelGetSystemTimeLow()+6000000U;
    while(running) {
        SceCtrlData pad;int chord=0;unsigned int now=sceKernelGetSystemTimeLow();
        memset(&pad,0,sizeof(pad));
        if(sceCtrlPeekBufferPositive(&pad,1)>0) {
            if((pad.Buttons&PATCH_CHORD)==PATCH_CHORD && !(pad.Buttons&PSP_CTRL_START)) chord=1;
            else if((pad.Buttons&CAPTURE_CHORD)==CAPTURE_CHORD && !(pad.Buttons&PSP_CTRL_SELECT)) chord=2;
        }
        if(chord!=pressed) {
            if(pressed==1 && !chord && !latched && now-held_since>=100000U && options.osd_toggle) {
                osd_reminder=0;osd_show(runtime_label);osd_force=1;log_event("STATUS_RECALL %s\n",runtime_label);
            }
            pressed=chord;held_since=now;latched=0;
        }
        if(chord && now-held_since>=1000000U && !latched) {
            latched=1;
            osd_reminder=0;
            /* Automatic failure deduplication lasts for the entire launch. */
            if(chord==1) {
                if((options.generic || preference>=PW_PREF_COMMUNITY) && !blacklist &&
                   (options.generic || eligible_count || native.installed || preference>0)) {
                    int community=eligible_count!=0;
                    int generic_available=options.generic || preference==PW_PREF_GENERIC;
                    int from=preference==PW_PREF_OFF?0:(preference==PW_PREF_GENERIC?3:(preference==PW_PREF_COMMUNITY?2:
                             (current_method?current_method:(requested?2:0))));
                    int next=from==2?(generic_available?3:0):(from==3?0:(community?2:(generic_available?3:0)));
                    result=serial[0]?preference_file(serial,1,next):-1;
                    if(result<0) {failure_log(10,"manual preference save failed");if(options.osd_toggle)osd_show("POPSWIDE: PREFERENCE SAVE FAILED");}
                    else {
                        preference=saved_method=next;
                        log_event("METHOD_SAVE requested=%d current=%d saved=%d\n",next,current_method,result);
                        if(session_wrote_patch || native.installed) {
                            restart_required=1;requested=0;restore_pending=active;restore_tries=0;
                            status(ST_OFF,options.osd_toggle);
                        } else if(next==PW_PREF_GENERIC && start_generic(options.osd_toggle)) requested=0;
                        else if(next==PW_PREF_GENERIC) {
                            requested=0;status(ST_NONE,options.osd_toggle);
                            failure_log(3,native.reason?native.reason:"generic disabled in configuration");
                        }
                        else {
                            requested=next!=0;selection_attempts=attempts_exhausted=0;next_selection=now;last=999;
                            activation_feedback=options.osd_toggle;pending_since=now;
                            status(requested?ST_PENDING:ST_OFF,options.osd_toggle);
                        }
                    }
                }
                else if(first==end) status(ST_NONE,options.osd_toggle);
                else if(blacklist || !eligible_count) status(state,options.osd_toggle);
                else {
                    requested=!requested;
                    result=preference_file(serial,1,requested);
                    if(result>=0) preference=requested;
                    log_event("TOGGLE requested=%d applied=%d preference_save=%d\n",requested,active,result);
                    if(result<0) {failure_log(10,"manual preference save failed");if(options.osd_toggle) osd_show("POPSWIDE: PREFERENCE SAVE FAILED");}
                    if(!requested) {
                        restore_pending=active;restore_tries=0;
                        status(ST_OFF,result>=0 && options.osd_toggle);
                    } else {
                        /* Explicit retries reset only the bounded readiness budget. */
                        selection_attempts=attempts_exhausted=0;next_selection=now;last=999;
                        log_event("RETRY_BEGIN budget=180 preference_ON is intent, not applied state\n");
                        restore_tries=0;
                        activation_feedback=options.osd_toggle;pending_since=now;
                        status(ST_PENDING,result>=0 && options.osd_toggle);
                    }
                }
            } else if(capture_active) {int saved=capture_end();
                if(!saved) failure_log(11,"diagnostic capture save failed");
                if(options.osd_toggle) osd_show(saved?"POPSWIDE: DIAGNOSTICS SAVED":"POPSWIDE: DIAGNOSTICS ERROR");}
            else {
                capture_begin(fw,serial,end-first,selected,requested,active);
                log_event("RUNTIME state=%d eligible=%u attempts=%u exhausted=%d confidence=%d\n",state,eligible_count,selection_attempts,attempts_exhausted,confidence);
                if(options.osd_toggle) osd_show("POPSWIDE: DIAGNOSTICS ON");
            }
        }
        if(requested && current_method!=PW_PREF_GENERIC && !restart_required && !selected && eligible_count && !attempts_exhausted && (int32_t)(now-next_selection)>=0) {
            result=select_program(&bus);++selection_attempts;
            next_selection=now+(selection_attempts<40?250000U:1000000U);
            if(result>0) {
                community_reason="community program selected after runtime memory validation";
                selected=1;confidence=result;stable=0;fingerprint=readiness_fingerprint(&bus);
                context_lost=0;
                pending_since=now;
                memset(&vm,0,sizeof(vm));vm.snapshot=result==1;restore_tries=0;active=0;
                log_event("SELECT confidence=%s name=%s codes=%u signatures=%u attempts=%u id=%02X%02X%02X%02X\n",
                          result==3?"independent_contexts":(result==2?"source_guard":"serial_and_instruction_shape_NOT_exact_revision"),
                          program.name,program.count,program.signature_count,selection_attempts,program.id[0],program.id[1],program.id[2],program.id[3]);
                last=999;
            } else if(result<0) {
                attempts_exhausted=1;log_event("REJECT selection=%d (corrupt/ambiguous)\n",result);
                community_reason=result==-1?"corrupt community program":"ambiguous equally ranked community programs";
                status(result==-1?ST_UNSUPPORTED:ST_BLOCKED,options.osd_startup);
                if(!experimental_manual && start_generic(activation_feedback)) requested=0;
            } else {
                if(result!=last) {log_event("WAIT selection=0 guard_or_instruction_missed=%u signature_missed=%u\n",selection_stats.guard_missed,selection_stats.signature_missed);last=result;}
                if(selection_attempts>=180) {attempts_exhausted=1;log_event("READINESS_TIMEOUT attempts=%u; manual ON may retry\n",selection_attempts);
                    community_reason="community memory guard/instruction signature did not match before readiness budget expired";
                    failure_log(12,community_reason);
                    if(!experimental_manual && start_generic(activation_feedback)) requested=0;
                    else status(ST_REVISION,activation_feedback);}
            }
        }
        if(selected && (requested || (restore_pending && restore_tries<3)) && now-last_run>=(active?16667U:100000U)) {
            int valid=pw_program_signatures(&bus,&program) && (confidence!=1 || pw_direct_ready(&bus,program.codes,program.count));
            PwVmReport report={0};last_run=now;changed=0;result=PW_OK;
            if(!valid && state!=ST_FAILED && !context_lost) {
                restore_pending=active;context_lost=1;selection_attempts=attempts_exhausted=0;next_selection=now+250000U;
                log_event("MEMORY_CHANGED selected program context lost; restoring owned replacements\n");
                failure_log(13,"selected community memory context changed; withdrawing owned writes and retrying");
                status(requested?ST_PENDING:ST_OFF,options.osd_startup);
            }
            if(restore_pending && restore_tries<3 && now-last_poll>=250000U) {
                result=pw_vm_restore_report(&bus,program.codes,program.count,&vm,&changed,&report);
                restore_conflicts+=report.restore_conflicted;++restore_tries;last_poll=now;
                log_event("RESTORE result=%d restored=%u conflicts=%u attempt=%u\n",result,changed,report.restore_conflicted,restore_tries);
                if(result!=PW_OK || report.restore_conflicted) failure_log(14,"community restoration failed or ownership conflicted");
                if(result==PW_OK) {
                    active=restore_pending=0;restore_tries=0;
                    if(!valid) {selected=0;memset(&vm,0,sizeof(vm));}
                    if(state==ST_OFF) status(ST_OFF,options.osd_toggle);
                } else if(restore_tries==3) {community_reason="community restoration failed/conflicted";status(ST_FAILED,options.osd_toggle);}
            } else if(!restore_pending && valid && requested && state!=ST_FAILED) {
                uint32_t current=readiness_fingerprint(&bus);
                if(!active && confidence==1 && (stable<3 || current!=fingerprint)) {
                    if(current!=fingerprint) stable=0;
                    fingerprint=current;++stable;
                } else {
                    int was_active=active;
                    result=pw_vm_run_report(&bus,program.codes,program.count,&vm,&changed,&report);
                    ++run_count;guard_misses+=report.guard_missed;guards_applied+=report.guards_already_applied;condition_fails+=report.conditions_failed;
                    if(changed) {active=1;session_wrote_patch=1;current_method=PW_PREF_COMMUNITY;}
                    if(result==PW_OK && active && !was_active) status(ST_ON,activation_feedback);
                    if(result!=PW_OK) {community_reason="community VM execution/readback failed";requested=0;restore_pending=active;restore_tries=0;status(ST_FAILED,options.osd_startup);}
                }
            }
            if(result!=last || (changed && log_writes<=16)) {
                if(changed || result!=PW_OK) log_event("ENGINE requested=%d result=%d writes=%u applied=%d guard_missed=%u condition_failed=%u restore_conflicted=%u\n",
                    requested,result,changed,active,report.guard_missed,report.conditions_failed,report.restore_conflicted);
                last=result;
            }
            /* OFF remains selected for an inexpensive later manual ON. */
            if(!valid && !restore_pending && !active) selected=0;
            if(requested && !active && now-pending_since>=150000000U) {
                selected=0;attempts_exhausted=1;log_event("ACTIVATION_TIMEOUT no writes; manual ON may retry\n");
                if(!experimental_manual && start_generic(activation_feedback)) requested=0;
                else status(ST_REVISION,activation_feedback);
            }
        }
        if(options.presentation_auto || options.presentation_fit) {
            int before=native.offset,before_x=native.offset_x,fit=native.fitted;
            pw_native_presentation(&native,now,options.presentation_auto|(options.presentation_fit<<1));
            if(before!=native.offset || before_x!=native.offset_x || fit!=native.fitted) log_event("PRESENT x=%d y=%d fit=%d mode=%u\n",native.offset_x,native.offset,native.fitted,pw_native_mode(&native));
            if(native.present_failed) failure_log(4,native.presentation_reason?native.presentation_reason:"presentation installation failed");
        }
        native_probe_tick(now);
        osd_tick();
        sceKernelDelayThread(osd_message?8333:(active?16667:50000));
    }
    if(selected && active) {
        PwVmReport report;
        result=pw_vm_restore_report(&bus,program.codes,program.count,&vm,&changed,&report);
        log_event("STOP restore_result=%d restored=%u conflicts=%u\n",result,changed,report.restore_conflicted);
    }
done:
    pw_native_stop(&native);
    if(native.reason && (strstr(native.reason,"withdrawal ownership") || strstr(native.reason,"changed before hook withdrawal")))
        failure_log(15,native.reason);
    if(running && osd_message) {
        for(i=0;i<600 && running && osd_message;++i) {osd_tick();sceKernelDelayThread(16667);}
    }
    osd_cleanup();osd_message=0;osd_reminder=0;
    if(capture_active) capture_end();
    if(db_fd>=0) {sceIoClose(db_fd);db_fd=-1;}
    return 0;
}
int module_start(SceSize args,void *argp) {
    int start_failed,error=0;
    (void)args;(void)argp;started=sceKernelGetSystemTimeLow();running=1;
    log_used=log_writes=log_dropped=capture_active=capture_finalizing=0;
    run_count=guard_misses=condition_fails=restore_conflicts=guards_applied=0;
    osd_message=0;
    osd_notification_draws=osd_remaining=osd_queued=0;
    osd_reminder=0;memset(&osd_layer,0,sizeof(osd_layer));
    runtime_label="POPSWIDE: INITIALIZING";session_wrote_patch=experimental_database=experimental_manual=0;
    failure_seen=report_sequence=osd_attempts=osd_draw_count=osd_invalid=last_frame=last_stride=last_format=0;
    failure_count=failure_suppressed=0;report_storage_failed=report_quota_full=0;
    community_reason="not inspected";running_serial[0]=0;osd_force=osd_bridge_disabled=0;
    native_probe_started=native_probe_checked=native_probe_done=native_probe_changed=native_probe_clamped=0;
    memset(native_probe_hits,0,sizeof(native_probe_hits));
    memset(native_probe_samples,0,sizeof(native_probe_samples));
    directory[0]=0;config_opened=0;startup_stage="module_start";startup_error=0;disc_stage="not inspected";disc_error=0;disc_format="not inspected";disc_prefix=0;
    plugin_location(args,argp);
    memset(&native,0,sizeof(native));native.block=-1;current_method=restart_required=saved_method=0;
    worker=sceKernelCreateThread("popswide",worker_main,0x30,0x3000,0,NULL);
    start_failed=worker<0;if(start_failed)error=worker;
    if(worker>=0) {int result=sceKernelStartThread(worker,0,NULL);
        if(result<0) {error=result;sceKernelDeleteThread(worker);worker=-1;start_failed=1;}}
    if(start_failed) {
        const char *boot=sceKernelInitFileName();
        discover_config(boot);runtime_fw=sceKernelDevkitVersion();
        startup_stage="worker thread creation/start";startup_error=error;
        log_event("STARTUP worker failed error=%08X plugin=%s\n",(unsigned int)error,plugin_directory);
        failure_log(28,"POPSWide worker thread creation/start failed");
    }
    return 0;
}
int module_stop(SceSize args,void *argp) {
    (void)args;(void)argp;running=0;
    if(worker>=0) {sceKernelWaitThreadEnd(worker,NULL);sceKernelDeleteThread(worker);worker=-1;}
    return 0;
}
