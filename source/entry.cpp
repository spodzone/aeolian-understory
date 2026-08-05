#include "processor.h"
#include "controller.h"
#include "cids.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"

#define stringPluginName "Aeolian Understory"

using namespace Steinberg::Vst;
using namespace AeolianUnderstory;

BEGIN_FACTORY_DEF ("xylophilist",
                   "https://sty.nu",
                   "mailto:xylophilist@sty.nu")

	DEF_CLASS2 (INLINE_UID_FROM_FUID (kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            stringPluginName,
	            Vst::kDistributable,
	            AeolianUnderstoryVST3Category,
	            FULL_VERSION_STR,
	            kVstVersionString,
	            Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            stringPluginName "Controller",
	            0,
	            "",
	            FULL_VERSION_STR,
	            kVstVersionString,
	            Controller::createInstance)

END_FACTORY
