// TrueLimit for Unreal Engine. MIT License. Copyright (c) 2026 Brekem.
#include "TrueLimitSubsystem.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "truelimit.h"

DEFINE_LOG_CATEGORY_STATIC(LogTrueLimit, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarEnable(TEXT("tl.Enable"), 1,
		TEXT("TrueLimit: 1 = with frame generation on, the frame limit / V-Sync caps what reaches the screen (default). 0 = off."));
	TAutoConsoleVariable<int32> CVarMultiplier(TEXT("tl.Multiplier"), 0,
		TEXT("TrueLimit: frames shown per real frame. 0 = detect (2 when frame generation is on, else 1). Values above 2 count as 2."));
	TAutoConsoleVariable<float> CVarRefreshHz(TEXT("tl.RefreshHz"), 0.f,
		TEXT("TrueLimit: refresh rate for V-Sync in Hz. 0 = read the primary display's exact rate."));

	// Console variables each frame generator registers when its plugin is loaded (missing = that plugin isn't there).
	const TCHAR* const FrameGenVars[] = {
		TEXT("r.FidelityFX.FI.Enabled"),     // AMD FSR 3/4 frame generation
		TEXT("r.XeFG.Enabled"),              // Intel XeSS frame generation
		TEXT("r.Streamline.DLSSG.Enable"),   // NVIDIA DLSS frame generation
	};
}

void UTrueLimitSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UTrueLimitSubsystem::Tick));
}

void UTrueLimitSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Super::Deinitialize();
}

bool UTrueLimitSubsystem::IsFrameGenerationOn()
{
	for (const TCHAR* Name : FrameGenVars)
	{
		if (const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name, false))
		{
			if (Var->GetInt() > 0)
			{
				return true;
			}
		}
	}
	return false;
}

bool UTrueLimitSubsystem::Tick(float DeltaTime)
{
	UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!Settings)
	{
		return true;
	}

	const double Now = FPlatformTime::Seconds();
	if (Now >= NextRefreshCheck)
	{
		const float Override = CVarRefreshHz.GetValueOnGameThread();
		RefreshHz = Override > 0.f ? Override : tl::DetectRefreshHz();
		NextRefreshCheck = Now + 2.0;   // the display can change (monitor switch, mode change)
	}

	const int32 Forced = CVarMultiplier.GetValueOnGameThread();
	const int32 Multiplier = Forced > 0 ? Forced : (IsFrameGenerationOn() ? 2 : 1);
	const float UserLimit = Settings->GetFrameRateLimit();

	if (CVarEnable.GetValueOnGameThread() == 0 || tl::EffectiveMultiplier(tl::Config{ 0.0, Multiplier }) == 1)
	{
		if (AppliedMaxFps >= 0.f)
		{
			// Give the normal limit back once.
			GEngine->SetMaxFPS(UserLimit);
			AppliedMaxFps = -1.f;
			UE_LOG(LogTrueLimit, Log, TEXT("TrueLimit: off; frame limit back to %.1f"), UserLimit);
		}
		return true;
	}

	tl::Config Config;
	Config.target_fps = UserLimit;
	Config.multiplier = Multiplier;
	Config.vsync = Settings->IsVSyncEnabled();
	Config.refresh_hz = RefreshHz;
	const float Real = static_cast<float>(tl::RealFrameTarget(Config));

	// Re-apply whenever the value differs: UGameUserSettings::ApplySettings writes its own limit back.
	const IConsoleVariable* MaxFps = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"), false);
	const float Current = MaxFps ? MaxFps->GetFloat() : -1.f;
	if (!FMath::IsNearlyEqual(Current, Real, 0.01f) || !FMath::IsNearlyEqual(AppliedMaxFps, Real, 0.01f))
	{
		GEngine->SetMaxFPS(Real);
		if (!FMath::IsNearlyEqual(AppliedMaxFps, Real, 0.01f))
		{
			UE_LOG(LogTrueLimit, Log, TEXT("TrueLimit: frame generation %dx, screen %.2f fps -> %.2f real fps (limit %.1f, V-Sync %s, %.3f Hz)"),
				tl::EffectiveMultiplier(Config), tl::OutputTarget(Config), Real, UserLimit, Config.vsync ? TEXT("on") : TEXT("off"), RefreshHz);
		}
		AppliedMaxFps = Real;
	}
	return true;
}
