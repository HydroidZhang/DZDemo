#include "Variant_Shooter/AbilityTasks/DZAbilityTask_PlayMontageForMeshAndWait.h"

#include "Abilities/GameplayAbility.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Variant_Shooter/Component/DZMeshMontageComponent.h"
#include "Variant_Shooter/Data/DZMultiMeshMontageData.h"

UDZAbilityTask_PlayMontageForMeshAndWait* UDZAbilityTask_PlayMontageForMeshAndWait::PlayMontageForMeshAndWait(
	UGameplayAbility* OwningAbility,
	FName TaskInstanceName,
	UDZMultiMeshMontageData* InMontageData,
	float InPlayRate,
	FName InStartSection,
	bool bInStopWhenAbilityEnds)
{
	UDZAbilityTask_PlayMontageForMeshAndWait* MyTask = NewAbilityTask<UDZAbilityTask_PlayMontageForMeshAndWait>(OwningAbility, TaskInstanceName);
	MyTask->MontageData = InMontageData;
	MyTask->PlayRate = InPlayRate;
	MyTask->StartSection = InStartSection;
	MyTask->bStopWhenAbilityEnds = bInStopWhenAbilityEnds;
	return MyTask;
}

void UDZAbilityTask_PlayMontageForMeshAndWait::Activate()
{
	Super::Activate();

	if (!Ability || !MontageData)
	{
		if (ShouldBroadcastAbilityTaskDelegates())
		{
			OnCancelled.Broadcast();
		}
		bHasBroadcastTerminalEvent = true;
		EndTask();
		return;
	}

	AActor* AvatarActor = GetAvatarActor();
	if (!AvatarActor)
	{
		if (ShouldBroadcastAbilityTaskDelegates())
		{
			OnCancelled.Broadcast();
		}
		bHasBroadcastTerminalEvent = true;
		EndTask();
		return;
	}

	UDZMeshMontageComponent* FoundComponent = AvatarActor->FindComponentByClass<UDZMeshMontageComponent>();
	if (!FoundComponent)
	{
		if (ShouldBroadcastAbilityTaskDelegates())
		{
			OnCancelled.Broadcast();
		}
		bHasBroadcastTerminalEvent = true;
		EndTask();
		return;
	}

	MeshMontageComponent = FoundComponent;

	// ── 专用服务器 / 服务器上未本地控制的 Pawn ─────────────────────────────────
	// 服务器不在本地播放任何动画，只负责更新复制��态（已在 PlayMontageForSlot 内完成）。
	// Task 在服务器侧静默结束，不广播 OnCancelled/OnCompleted，避免蓝图走到错误分支。
	if (const ACharacter* Character = Cast<ACharacter>(AvatarActor))
	{
		if (Character->HasAuthority() && !Character->IsLocallyControlled())
		{
			FoundComponent->PlayMontageForSlot(MontageData, PlayRate, StartSection);
			bHasBroadcastTerminalEvent = true; // 标记为已处理，阻止 OnDestroy 再次停止动画
			EndTask();
			return;
		}
	}

	// ── 本地播放路径（主控端 / Listen Server 本地玩家） ─────────────────────────
	MontageEndedHandle = FoundComponent->OnMontageEnded().AddUObject(this, &ThisClass::HandleMontageEnded);

	FoundComponent->PlayMontageForSlot(MontageData, PlayRate, StartSection);
	PlayedMontage = FoundComponent->GetActiveMontageForSlot(MontageData->SlotName);

	if (!PlayedMontage.IsValid())
	{
		UnbindMontageEndedDelegate();
		if (ShouldBroadcastAbilityTaskDelegates())
		{
			OnCancelled.Broadcast();
		}
		bHasBroadcastTerminalEvent = true;
		EndTask();
		return;
	}

	SetWaitingOnAvatar();
}

void UDZAbilityTask_PlayMontageForMeshAndWait::ExternalCancel()
{
	UnbindMontageEndedDelegate();
	StopPlayingMontage();

	if (!bHasBroadcastTerminalEvent && ShouldBroadcastAbilityTaskDelegates())
	{
		OnCancelled.Broadcast();
		bHasBroadcastTerminalEvent = true;
	}

	Super::ExternalCancel();
}

void UDZAbilityTask_PlayMontageForMeshAndWait::OnDestroy(bool bInOwnerFinished)
{
	UnbindMontageEndedDelegate();

	if (bStopWhenAbilityEnds && !bHasBroadcastTerminalEvent)
	{
		StopPlayingMontage();
	}

	Super::OnDestroy(bInOwnerFinished);
}

void UDZAbilityTask_PlayMontageForMeshAndWait::HandleMontageEnded(FName SlotName, UAnimMontage* Montage, bool bInterrupted)
{
	if (!MontageData || SlotName != MontageData->SlotName || Montage != PlayedMontage.Get())
	{
		return;
	}

	UnbindMontageEndedDelegate();

	if (!bHasBroadcastTerminalEvent && ShouldBroadcastAbilityTaskDelegates())
	{
		if (bInterrupted)
		{
			OnInterrupted.Broadcast();
		}
		else
		{
			OnCompleted.Broadcast();
		}
		bHasBroadcastTerminalEvent = true;
	}

	EndTask();
}

void UDZAbilityTask_PlayMontageForMeshAndWait::UnbindMontageEndedDelegate()
{
	if (MeshMontageComponent.IsValid() && MontageEndedHandle.IsValid())
	{
		MeshMontageComponent->OnMontageEnded().Remove(MontageEndedHandle);
		MontageEndedHandle.Reset();
	}
}

bool UDZAbilityTask_PlayMontageForMeshAndWait::StopPlayingMontage() const
{
	if (!MeshMontageComponent.IsValid() || !MontageData || !PlayedMontage.IsValid())
	{
		return false;
	}

	if (MeshMontageComponent->GetActiveMontageForSlot(MontageData->SlotName) != PlayedMontage.Get())
	{
		return false;
	}

	MeshMontageComponent->StopMontageForSlot(MontageData->SlotName);
	return true;
}

