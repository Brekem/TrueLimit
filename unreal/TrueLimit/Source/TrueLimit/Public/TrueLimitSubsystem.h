// TrueLimit for Unreal Engine. MIT License. Copyright (c) 2026 Brekem.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/EngineSubsystem.h"
#include "TrueLimitSubsystem.generated.h"

/**
 * Makes the game's frame limit (or V-Sync) cap what reaches the screen when frame generation is on: with a 60 fps limit
 * and FSR / XeFG / DLSS-G frame generation, the engine renders 30 real frames and the generator adds 30. Never plans for
 * more than one generated frame per real frame.
 *
 * Works on its own once the plugin is enabled: every frame it reads the frame limit and V-Sync from UGameUserSettings,
 * checks whether a frame generator is on, and sets t.MaxFPS to the real-frame target. Turning frame generation off
 * gives the normal limit back. Console variables: tl.Enable, tl.Multiplier, tl.RefreshHz.
 */
UCLASS()
class TRUELIMIT_API UTrueLimitSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Real frames per second being capped at right now. 0 when TrueLimit isn't capping (off, or no frame generation). */
	UFUNCTION(BlueprintCallable, Category = "TrueLimit")
	float GetRealFrameTarget() const { return AppliedMaxFps > 0.f ? AppliedMaxFps : 0.f; }

	/** Whether a frame generator (AMD FSR, Intel XeFG or NVIDIA DLSS-G) is turned on. */
	UFUNCTION(BlueprintCallable, Category = "TrueLimit")
	static bool IsFrameGenerationOn();

	/** Refresh rate in Hz used for V-Sync (tl.RefreshHz if set, else the primary display's exact rate). 0 if unknown. */
	UFUNCTION(BlueprintCallable, Category = "TrueLimit")
	float GetRefreshHz() const { return static_cast<float>(RefreshHz); }

private:
	bool Tick(float DeltaTime);

	FTSTicker::FDelegateHandle TickHandle;
	/** What TrueLimit last wrote to t.MaxFPS; negative when it isn't in control. */
	float AppliedMaxFps = -1.f;
	double RefreshHz = 0.0;
	double NextRefreshCheck = 0.0;
};
