/*
 * MiniPPM: the platform's peak power manager, ApplePPM, with CPMS (its power budgets).
 *
 * Why it exists. iOS's power budgets go through CPMS.framework: -[CPMSAgent init] opens a user client on the
 * IOService of class ApplePPM and registers for its notifications, and returns nil when there is none; +[CPMSAgent sharedCPMSAgent] makes none unless the platform supports CPMS
 * for some client ("CPMS not supported on current platform"). The baseband manager (libBasebandManagerICE, CPMSModule::bootstrap) makes its agent unconditionally and asserts
 * when it is nil ("ABM ASSERT fCPMSAgent"), so CommCenter crash-looped as soon as the phone had a baseband. Every
 * iPhone has the service (the iPhone 11's is AppleT8030PPM, the 12's ApplePPMCPMS); this kernel had none.
 *
 * What this is. The service and its user client, which opens. The property CPMSSupported says whether the platform
 * runs CPMS: +[CPMSAgent isCPMSSupported] is isCPMSSupportedForClient:0, and CPMS client 0 maps to PPM id 0xff, which
 * only a non-zero number (all clients) satisfies -- an array naming the baseband alone does not, so it is all or
 * nothing. With boot-arg baseband=1 it is 1, otherwise 0 (and nothing changes for a phone without the cellular
 * bridge). Selectors are not answered yet (kIOReturnUnsupported; ABM: "Register client call to PPM failed", not
 * fatal; wifid, ospredictiond and the like see the same). Each selector a program asks for is logged once.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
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
	/*
	 * CPMS is all or nothing: +[CPMSAgent isCPMSSupported] asks about CPMS client 0, which maps to no PPM client, so it
	 * is true only when CPMSSupported says every client (a non-zero number), and without it sharedCPMSAgent is nil.
	 * The baseband managers (libBasebandManager, libBasebandManagerICE) need it; with baseband=1 it is on, else off.
	 */
	uint32_t baseband = 0;

	PE_parse_boot_argn("baseband", &baseband, sizeof(baseband));
	OSNumber * supported = OSNumber::withNumber(baseband != 0 ? 1ULL : 0ULL, 32);

	setProperty("CPMSSupported", supported);
	OSSafeReleaseNULL(supported);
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
