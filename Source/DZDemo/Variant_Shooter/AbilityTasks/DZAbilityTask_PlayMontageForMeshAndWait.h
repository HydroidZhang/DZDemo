#pragma once

#include "CoreMinimal.h"
#include "Abilities/Tasks/AbilityTask.h"
#include "DZAbilityTask_PlayMontageForMeshAndWait.generated.h"

class UAnimMontage;
class UDZMeshMontageComponent;
class UDZMultiMeshMontageData;
class UGameplayAbility;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDZPlayMontageForMeshWaitDelegate);

UCLASS()
class DZDEMO_API UDZAbilityTask_PlayMontageForMeshAndWait : public UAbilityTask
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Ability|Tasks", meta = (DisplayName = "Play Montage For Mesh And Wait", HidePin = "OwningAbility", DefaultToSelf = "OwningAbility", BlueprintInternalUseOnly = "TRUE"))
	static UDZAbilityTask_PlayMontageForMeshAndWait* PlayMontageForMeshAndWait(
		UGameplayAbility* OwningAbility,
		FName TaskInstanceName,
		UDZMultiMeshMontageData* InMontageData,
		float InPlayRate = 1.0f,
		FName InStartSection = NAME_None,
		bool bInStopWhenAbilityEnds = true);

	UPROPERTY(BlueprintAssignable)
	FDZPlayMontageForMeshWaitDelegate OnCompleted;

	UPROPERTY(BlueprintAssignable)
	FDZPlayMontageForMeshWaitDelegate OnInterrupted;

	UPROPERTY(BlueprintAssignable)
	FDZPlayMontageForMeshWaitDelegate OnCancelled;

	virtual void Activate() override;
	virtual void ExternalCancel() override;
	virtual void OnDestroy(bool bInOwnerFinished) override;

private:
	void HandleMontageEnded(FName SlotName, UAnimMontage* Montage, bool bInterrupted);
	void UnbindMontageEndedDelegate();
	bool StopPlayingMontage() const;

	UPROPERTY()
	TObjectPtr<UDZMultiMeshMontageData> MontageData = nullptr;

	float PlayRate = 1.0f;
	FName StartSection = NAME_None;
	bool bStopWhenAbilityEnds = true;
	bool bHasBroadcastTerminalEvent = false;

	TWeakObjectPtr<UDZMeshMontageComponent> MeshMontageComponent;
	TWeakObjectPtr<UAnimMontage> PlayedMontage;
	FDelegateHandle MontageEndedHandle;
};

