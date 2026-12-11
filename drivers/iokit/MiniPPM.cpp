/*
 * MiniPPM: the platform's peak power manager, ApplePPM, with CPMS (its power budgets).
 *
 * Why it exists. iOS's power budgets go through CPMS.framework: -[CPMSAgent init] opens a user client on the
 * IOService of class ApplePPM and registers for its notifications, and returns nil when there is none; +[CPMSAgent sharedCPMSAgent] makes none unless the platform supports CPMS
 * for some client ("CPMS not supported on current platform"). The baseband manager (libBasebandManagerICE, CPMSModule::bootstrap) makes its agent unconditionally and asserts
 * when it is nil ("ABM ASSERT fCPMSAgent"), so CommCenter crash-looped as soon as the phone had a baseband. Every
 * iPhone has the service (the iPhone 11's is AppleT8030PPM, the 12's ApplePPMCPMS); this kernel had none.
 *
 * What this is. The service and its user client, which opens. The property CPMSSupported says which CPMS clients
 * the platform runs, as ApplePPMCPMS::establishCPMSSupport sets it: the number 1 for every client, or, when the
 * device tree names some ("cpms-supported-client-ids" on the PPM node), an array of their PPM ids. CPMS.framework
 * reads it into one bit per PPM id (+[CPMSAgent isCPMSSupportedForClient:], CPMSClientIdToPPMClientId:), and
 * sharedCPMSAgent exists when any client is supported. Only the baseband is served here: with boot-arg baseband=1
 * the property is the array {7}, the PPM id of CPMS client 4, the baseband manager's (CPMSModule::initPowerConfig_sync);
 * otherwise 0, and nothing changes for a phone without the cellular bridge. Every client was enabled before, and
 * then audiomxd (MediaExperience PowerManager_InitializeCPMSForAudio, client 5) registered too, with power levels
 * from the virtual audio device's thermal budget range, which our audio stack doesn't have; CPMS asserted
 * "Empty powerlevels dictionary" and audiomxd crash-looped. Selectors are not answered yet (kIOReturnUnsupported;
 * ABM: "Register client call to PPM failed", not fatal). Each selector a program asks for is logged once.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSNumber.h>
#include <sys/systm.h>
#include <sys/proc.h>
#include <pexpert/pexpert.h>

#include "MiniDrivers.h"

class ApplePPM : public IOService
{
	OSDeclareDefaultStructors(ApplePPM);

public:
	virtual bool start(IOService * provider) APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(ApplePPM, IOService);

bool
ApplePPM::start(IOService * provider)
{
	if (!IOService::start(provider)) {
		return false;
	}
	/* CPMS client 4 (the baseband manager) is PPM id 7; CPMS.framework's CPMSClientIdToPPMClientId: table. */
	static const unsigned long long kPPMClientBaseband = 7;
	uint32_t baseband = 0;

	PE_parse_boot_argn("baseband", &baseband, sizeof(baseband));
	if (baseband != 0) {
		OSNumber * id = OSNumber::withNumber(kPPMClientBaseband, 32);
		OSArray * ids = id != NULL ? OSArray::withObjects((const OSObject **)&id, 1, 1) : NULL;

		if (ids != NULL) {
			setProperty("CPMSSupported", ids);
		}
		OSSafeReleaseNULL(ids);
		OSSafeReleaseNULL(id);
	} else {
		OSNumber * none = OSNumber::withNumber(0ULL, 32);

		setProperty("CPMSSupported", none);
		OSSafeReleaseNULL(none);
	}
	setProperty(kIOUserClientClassKey, "ApplePPMUserClient");
	setName("ApplePPM");
	registerService();
	return true;
}

class ApplePPMUserClient : public IOUserClient
{
	OSDeclareDefaultStructors(ApplePPMUserClient);

public:
	virtual IOReturn clientClose(void) APPLE_KEXT_OVERRIDE;
	virtual IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments * args,
	    IOExternalMethodDispatch * dispatch, OSObject * target, void * reference) APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(ApplePPMUserClient, IOUserClient);

IOReturn
ApplePPMUserClient::clientClose(void)
{
	if (!isInactive()) {
		terminate();
	}
	return kIOReturnSuccess;
}

IOReturn
ApplePPMUserClient::externalMethod(uint32_t selector, IOExternalMethodArguments * args,
    IOExternalMethodDispatch * dispatch, OSObject * target, void * reference)
{
	static volatile UInt32 asked[2];        /* selectors 0-63 already logged (CPMS uses 0x1a-0x2f) */
	UInt32 bit = 1U << (selector & 31);

	if (selector < 64 && !(OSBitOrAtomic(bit, &asked[selector >> 5]) & bit)) {
		char procname[33] = "";

		proc_selfname(procname, sizeof(procname));
		printf("MiniPPM: %s[%d] asks selector %#x (structure %u in, %u out): not answered yet\n", procname,
		    proc_selfpid(), selector, args->structureInputSize, args->structureOutputSize);
	}
	(void)dispatch;
	(void)target;
	(void)reference;
	return kIOReturnUnsupported;
}

void
MiniPPMStart(void)
{
	IOService * resources = IOService::getResourceService();
	ApplePPM * ppm = OSTypeAlloc(ApplePPM);

	if (resources == NULL || ppm == NULL || !ppm->init() || !ppm->attach(resources)) {
		OSSafeReleaseNULL(ppm);
		printf("MiniPPM: cannot create the service\n");
		return;
	}
	if (!ppm->start(resources)) {
		ppm->detach(resources);
	}
	ppm->release();
}
