/*
 * Adreno740's NativeAdrenoPublish.cpp calls the sheng scheduler hook
 * sheng_sched_note_gpu_client_thread() as a weak import.  The iceland device
 * repository uses its own scheduler mechanism (AGXAccelerator / icesched_gpu)
 * and does not apply UniXNU-sheng's sheng-edge-prime-cpu.patch, so provide a
 * no-op definition to satisfy the XNU kernel static link.
 */
void sheng_sched_note_gpu_client_thread(void)
{
}

/*
 * Link fix for UniXNU 45d3308c + UniXNU-iceland f77b02bb (run #52385518909).
 *
 * On arm64e the static kernel link cannot leave weak imports undefined: the
 * authenticated pointer of an undefined weak symbol fails the link.  The newer
 * ArmCpu, AppleKeyStoreState, GopFramebuffer (NativeGOPPresenter) and RamBlock
 * reference optional board hooks that UniXNU-iceland / UniXNU-sheng would
 * normally provide, but iceland does not build those providers.  Each default
 * below matches the "provider absent" behaviour the caller already codes for
 * (address checks against NULL), with the exact C linkage and signature of the
 * upstream declaration.
 */
#include <stdint.h>
#include <stdbool.h>

/* ArmCpu.cpp: extern "C" bool sheng_sched_has_active_gpu_render(void) */
bool sheng_sched_has_active_gpu_render(void)
{
	return false;
}

/* ArmCpu.cpp / NativeLegacyDisplay.cpp: extern "C" volatile uint32_t sheng_system_sleeping */
volatile uint32_t sheng_system_sleeping = 0;

/* ArmCpu.cpp: extern "C" volatile uint32_t native_external_display_active */
volatile uint32_t native_external_display_active = 0;

/* ArmCpu.cpp: extern "C" volatile uint32_t native_legacy_panel_off
 * (defined by sheng's GopFramebuffer NativeLegacyDisplay.cpp; iceland builds its
 * own package/dp/NativeLegacyDisplay.cpp which does not define it). 0 = panel on. */
volatile uint32_t native_legacy_panel_off = 0;

/* ArmCpu.cpp idle hooks: normally defined by sheng-psci-idle.patch in XNU.
 * NULL until ArmCpu installs its PSCI idle handlers (only when armcpu-psci-idle != 0).
 * cpu_id_t / boolean_t are pointer-width-irrelevant here: these are data symbols. */
int (*arm64_platform_idle_enter_hook)(void *cpu_id, int no_local_timer,
                                      int (*migrate_local_timers)(void)) = 0;
void (*arm64_platform_idle_resume_hook)(void *cpu_id) = 0;

/* IcelandBatteryProbe.cpp telemetry counters (optional ArmCpu exports). */
volatile uint64_t armcpu_psci_idle_entries[8] = {0};
volatile uint32_t armcpu_psci_idle_fails[8] = {0};
volatile uint32_t armcpu_sleep_psci_entries = 0;
volatile uint32_t armcpu_sleep_psci_depth = 0;

/* IcelandDwc3.cpp: void armcpu_psci_idle_hold(uint32_t bit, bool hold) (extern "C"). */
void armcpu_psci_idle_hold(uint32_t bit, bool hold)
{
	(void)bit;
	(void)hold;
}

/* NativeKeyStoreEvents.cpp optional diagnostics / policy hooks (extern "C"). */
void native_aks_call_detail(uint32_t selector, uint32_t scalar_in_count, uint64_t scalar_in0, int32_t result)
{
	(void)selector;
	(void)scalar_in_count;
	(void)scalar_in0;
	(void)result;
}

/* Same defaults as UniXNU-sheng package/KeyStoreProbe.cpp: on macOS both are 1
 * unless the boot-arg aks-user-notfound / aks-screen-lock overrides them. */
extern int PE_parse_boot_argn(const char *name, void *out, int max_len);

int native_aks_per_user_not_found(void)
{
	int mode = 1;
	unsigned value = 0;
	if (PE_parse_boot_argn("aks-user-notfound", &value, sizeof(value)))
		mode = (value != 0) ? 1 : 0;
	return mode;
}

int native_aks_soft_screen_lock(void)
{
	int mode = 1;
	unsigned value = 0;
	if (PE_parse_boot_argn("aks-screen-lock", &value, sizeof(value)))
		mode = (value != 0) ? 1 : 0;
	return mode;
}

/*
 * NativeGOPPresenter.cpp (GopFramebuffer 9c23b50) calls these; they are defined in
 * sheng's NativeLegacyDisplay.cpp, not in iceland's package/dp copy.  Iceland's
 * display class has no bindGpuPresenter/markGpuDelivered, so record nothing.
 */
struct IOService;
void native_legacy_gpu_bind(void *display, void *presenter)
{
	(void)display;
	(void)presenter;
}

__attribute__((visibility("hidden"))) void native_legacy_gpu_delivered(void *display)
{
	(void)display;
}

/*
 * RamBlock NativeRamBlock.cpp: int native_ufs_store_readv(const NativeUfsStoreRun *, uint32_t)
 * weak import, defined by ShengUfs NativeUfs.cpp.  Iceland's storage archive provides
 * native_ufs_store_read() instead.  Because this definition makes &native_ufs_store_readv
 * non-NULL, RamBlock will call it, so it must really read: serve each run with the
 * iceland native_ufs_store_read().  Layout matches ShengUfs/RamBlock NativeUfsStoreRun.
 */
struct NativeUfsStoreRun {
	uint64_t rel;
	uint32_t blocks;
	void *dst;
};

extern int native_ufs_store_read(uint64_t block, uint32_t count, void *dst);

int native_ufs_store_readv(const struct NativeUfsStoreRun *runs, uint32_t count)
{
	uint32_t i;

	if (!runs || !count || count > 16)
		return 0;
	for (i = 0; i < count; ++i) {
		if (!runs[i].dst || !runs[i].blocks)
			return 0;
		if (!native_ufs_store_read(runs[i].rel, runs[i].blocks, runs[i].dst))
			return 0;
	}
	return 1;
}
