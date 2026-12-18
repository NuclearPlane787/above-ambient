#include "AboveAmbient.h"

#include "AACaptureRunner.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogAboveAmbient);

class FAboveAmbientModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		// Harness hook: does nothing unless the process was started with -AACapture=<png>.
		FAACaptureRunner::StartIfRequested();
	}

	virtual void ShutdownModule() override
	{
		FAACaptureRunner::Stop();
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FAboveAmbientModule, AboveAmbient, "AboveAmbient");
