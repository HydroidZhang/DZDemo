// Fill out your copyright notice in the Description page of Project Settings.

#include "Variant_Shooter/Component/DZMeshMontageComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "DZDemoCharacter.h"
#include "Data/DZMultiMeshMontageData.h"
#include "GameFramework/Character.h"
#include "Net/UnrealNetwork.h"

UDZMeshMontageComponent::UDZMeshMontageComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicated(true);
	RepMontageStates.OwnerComponent = this;
}

void FDZRepMontageArray::PostReplicatedAdd(const TArrayView<int32> AddedIndices, int32 FinalSize)
{
	if (!OwnerComponent)
	{
		return;
	}

	AActor* Owner = OwnerComponent->GetOwner();
	if (!Owner || Owner->GetLocalRole() != ROLE_SimulatedProxy)
	{
		return;
	}

	for (const int32 Index : AddedIndices)
	{
		if (Items.IsValidIndex(Index))
		{
			OwnerComponent->HandleReplicatedMontageStateChanged(Items[Index]);
		}
	}
}

void FDZRepMontageArray::PostReplicatedChange(const TArrayView<int32> ChangedIndices, int32 FinalSize)
{
	if (!OwnerComponent)
	{
		return;
	}

	AActor* Owner = OwnerComponent->GetOwner();
	if (!Owner || Owner->GetLocalRole() != ROLE_SimulatedProxy)
	{
		return;
	}

	for (const int32 Index : ChangedIndices)
	{
		if (Items.IsValidIndex(Index))
		{
			OwnerComponent->HandleReplicatedMontageStateChanged(Items[Index]);
		}
	}
}

void FDZRepMontageArray::PreReplicatedRemove(const TArrayView<int32> RemovedIndices, int32 FinalSize)
{
	if (!OwnerComponent)
	{
		return;
	}

	AActor* Owner = OwnerComponent->GetOwner();
	if (!Owner || Owner->GetLocalRole() != ROLE_SimulatedProxy)
	{
		return;
	}

	for (const int32 Index : RemovedIndices)
	{
		if (Items.IsValidIndex(Index))
		{
			OwnerComponent->HandleReplicatedMontageStateRemoved(Items[Index].SlotName);
		}
	}
}

FDZRepMontageItem* FDZRepMontageArray::FindBySlot(FName SlotName)
{
	return Items.FindByPredicate([SlotName](const FDZRepMontageItem& Item)
	{
		return Item.SlotName == SlotName;
	});
}

const FDZRepMontageItem* FDZRepMontageArray::FindBySlot(FName SlotName) const
{
	return Items.FindByPredicate([SlotName](const FDZRepMontageItem& Item)
	{
		return Item.SlotName == SlotName;
	});
}

void UDZMeshMontageComponent::BeginPlay()
{
	Super::BeginPlay();
	RepMontageStates.OwnerComponent = this;
}

void UDZMeshMontageComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDZMeshMontageComponent, RepMontageStates);
}

// ─────────────────────────────────── 公共接口 ───────────────────────────────────

void UDZMeshMontageComponent::PlayMontageForSlot(UDZMultiMeshMontageData* Data, float PlayRate, FName StartSection)
{
	if (!Data) return;

	ADZDemoCharacter* Character = Cast<ADZDemoCharacter>(GetOwner());
	if (!Character) return;

	const float FinalPlayRate = FMath::IsNearlyZero(PlayRate) ? Data->DefaultPlayRate : PlayRate;
	const FName SlotName = Data->SlotName;

	// ── 专用服务器 / 服务器上未本地控制的 Pawn ─────────────────────────────
	// 服务器不需要在本机播 FP 动画，只负责更新复制状态通知所有模拟端。
	// 如果在 Listen Server 上本地控制（IsLocallyControlled），则继续往下走正常播放路径。
	if (Character->HasAuthority() && !Character->IsLocallyControlled())
	{
		ServerUpdateRepState(Data, FinalPlayRate);
		return;
	}

	// ── 本地播放路径（主控端 / Listen Server 本地玩家） ─────────────────────
	USkeletalMeshComponent* TargetMesh = GetTargetMesh();
	if (!TargetMesh) return;

	UAnimInstance* AnimInstance = TargetMesh->GetAnimInstance();
	if (!AnimInstance) return;

	const bool bUsingTPMesh = (TargetMesh == Character->GetMesh());
	UAnimMontage* MontageToPlay = bUsingTPMesh ? Data->MontageTP : Data->MontageFP;
	if (!MontageToPlay) return;

	// 停止同槽旧实例
	if (FDZMontageRuntimeData* ExistingData = ActiveMontageStates.Find(SlotName))
	{
		if (ExistingData->AnimInstance && ExistingData->Montage)
		{
			ExistingData->AnimInstance->Montage_Stop(0.2f, ExistingData->Montage);
		}
	}

	const float PlayedLength = AnimInstance->Montage_Play(MontageToPlay, FinalPlayRate);
	if (PlayedLength <= 0.0f) return;

	if (StartSection != NAME_None)
	{
		AnimInstance->Montage_JumpToSection(StartSection, MontageToPlay);
	}

	BindMontageEndedDelegate(AnimInstance, MontageToPlay, SlotName);

	FDZMontageRuntimeData& RuntimeData = ActiveMontageStates.FindOrAdd(SlotName);
	RuntimeData.Montage      = MontageToPlay;
	RuntimeData.Mesh         = TargetMesh;
	RuntimeData.AnimInstance = AnimInstance;
	RuntimeData.PlayRate     = FinalPlayRate;
	RuntimeData.bUsingTPMesh = bUsingTPMesh;

	// Listen Server 本地玩家：本地已播，同时更新复制状态。
	if (Character->HasAuthority())
	{
		ServerUpdateRepState(Data, FinalPlayRate);
	}
}

void UDZMeshMontageComponent::StopMontageForSlot(FName SlotName, float BlendOutTime)
{
	if (FDZMontageRuntimeData* RuntimeData = ActiveMontageStates.Find(SlotName))
	{
		if (RuntimeData->AnimInstance && RuntimeData->Montage)
		{
			RuntimeData->AnimInstance->Montage_Stop(BlendOutTime, RuntimeData->Montage);
		}
		ActiveMontageStates.Remove(SlotName);
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		ServerClearRepState(SlotName);
	}
}

void UDZMeshMontageComponent::StopAllMontages(float BlendOutTime)
{
	for (TPair<FName, FDZMontageRuntimeData>& Pair : ActiveMontageStates)
	{
		FDZMontageRuntimeData& RuntimeData = Pair.Value;
		if (RuntimeData.AnimInstance && RuntimeData.Montage)
		{
			RuntimeData.AnimInstance->Montage_Stop(BlendOutTime, RuntimeData.Montage);
		}
	}
	ActiveMontageStates.Empty();

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		RepMontageStates.Items.Empty();
		RepMontageStates.MarkArrayDirty();
	}

	SimulatedPlayInstanceIds.Empty();
	SimulatedPlayRates.Empty();
}

void UDZMeshMontageComponent::SetPlayRateForSlot(FName SlotName, float NewPlayRate)
{
	if (FDZMontageRuntimeData* RuntimeData = ActiveMontageStates.Find(SlotName))
	{
		if (RuntimeData->AnimInstance && RuntimeData->Montage)
		{
			if (FAnimMontageInstance* MontageInstance = RuntimeData->AnimInstance->GetActiveInstanceForMontage(RuntimeData->Montage))
			{
				MontageInstance->SetPlayRate(NewPlayRate);
				RuntimeData->PlayRate = NewPlayRate;
			}
		}
	}

	// 服务器：同步速率到复制状态
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		for (FDZRepMontageItem& State : RepMontageStates.Items)
		{
			if (State.SlotName == SlotName)
			{
				State.PlayRate = NewPlayRate;
				RepMontageStates.MarkItemDirty(State);
				break;
			}
		}
	}

	if (GetOwner() && GetOwner()->GetLocalRole() == ROLE_SimulatedProxy)
	{
		SimulatedPlayRates.Add(SlotName, NewPlayRate);
	}
}

UAnimMontage* UDZMeshMontageComponent::GetActiveMontageForSlot(FName SlotName) const
{
	if (const FDZMontageRuntimeData* RuntimeData = ActiveMontageStates.Find(SlotName))
	{
		return RuntimeData->Montage;
	}
	return nullptr;
}

// ─────────────────────────────────── 私有辅助 ───────────────────────────────────

void UDZMeshMontageComponent::BindMontageEndedDelegate(UAnimInstance* AnimInstance, UAnimMontage* Montage, FName SlotName)
{
	FOnMontageEnded AnimMontageEndedDelegate;
	AnimMontageEndedDelegate.BindWeakLambda(this,
		[this, WeakAI = TWeakObjectPtr<UAnimInstance>(AnimInstance), SlotName, Montage]
		(UAnimMontage* EndedMontage, bool bInterrupted)
		{
			if (!WeakAI.IsValid() || EndedMontage != Montage) return;

			this->MontageEndedDelegate.Broadcast(SlotName, EndedMontage, bInterrupted);

			if (const FDZMontageRuntimeData* State = ActiveMontageStates.Find(SlotName))
			{
				if (State->AnimInstance == WeakAI.Get() && State->Montage == EndedMontage)
				{
					ActiveMontageStates.Remove(SlotName);
				}
			}
		});
	AnimInstance->Montage_SetEndDelegate(AnimMontageEndedDelegate, Montage);
}

void UDZMeshMontageComponent::ServerUpdateRepState(UDZMultiMeshMontageData* Data, float InPlayRate)
{
	if (!Data || !Data->MontageTP) return;

	if (FDZRepMontageItem* ExistingState = RepMontageStates.FindBySlot(Data->SlotName))
	{
		ExistingState->MontageTP = Data->MontageTP;
		ExistingState->PlayRate = InPlayRate;
		++ExistingState->PlayInstanceId;
		RepMontageStates.MarkItemDirty(*ExistingState);
		return;
	}

	FDZRepMontageItem NewState;
	NewState.MontageTP = Data->MontageTP;
	NewState.SlotName  = Data->SlotName;
	NewState.PlayRate  = InPlayRate;
	NewState.PlayInstanceId = 1;
	FDZRepMontageItem& AddedState = RepMontageStates.Items.Add_GetRef(NewState);
	RepMontageStates.MarkItemDirty(AddedState);
}

void UDZMeshMontageComponent::ServerClearRepState(FName InSlotName)
{
	const int32 Index = RepMontageStates.Items.IndexOfByPredicate(
		[InSlotName](const FDZRepMontageItem& State)
	{
			return State.SlotName == InSlotName;
		});

	if (Index != INDEX_NONE)
	{
		RepMontageStates.Items.RemoveAt(Index);
		RepMontageStates.MarkArrayDirty();
	}
}

void UDZMeshMontageComponent::SimulatedPlay(const FDZRepMontageItem& State)
{
	ADZDemoCharacter* Character = Cast<ADZDemoCharacter>(GetOwner());
	if (!Character || !State.MontageTP) return;

	USkeletalMeshComponent* TPMesh = Character->GetMesh();
	if (!TPMesh) return;

	UAnimInstance* AnimInstance = TPMesh->GetAnimInstance();
	if (!AnimInstance) return;

	// 停止同槽旧实例
	if (FDZMontageRuntimeData* Existing = ActiveMontageStates.Find(State.SlotName))
	{
		if (Existing->AnimInstance && Existing->Montage)
		{
			Existing->AnimInstance->Montage_Stop(0.2f, Existing->Montage);
		}
	}

	const float PlayedLength = AnimInstance->Montage_Play(State.MontageTP, State.PlayRate);
	if (PlayedLength <= 0.f) return;

	BindMontageEndedDelegate(AnimInstance, State.MontageTP, State.SlotName);

	FDZMontageRuntimeData& RuntimeData = ActiveMontageStates.FindOrAdd(State.SlotName);
	RuntimeData.Montage      = State.MontageTP;
	RuntimeData.Mesh         = TPMesh;
	RuntimeData.AnimInstance = AnimInstance;
	RuntimeData.PlayRate     = State.PlayRate;
	RuntimeData.bUsingTPMesh = true;
}

void UDZMeshMontageComponent::HandleReplicatedMontageStateChanged(const FDZRepMontageItem& State)
{
	AActor* Owner = GetOwner();
	if (!Owner || Owner->GetLocalRole() != ROLE_SimulatedProxy)
	{
		return;
	}

	const int32* PreviousPlayInstanceId = SimulatedPlayInstanceIds.Find(State.SlotName);
	const float* PreviousPlayRate = SimulatedPlayRates.Find(State.SlotName);
	const UAnimMontage* CurrentMontage = GetActiveMontageForSlot(State.SlotName);

	const bool bIsNewSlot = (PreviousPlayInstanceId == nullptr);
	const bool bNewPlaybackInstance = bIsNewSlot || (*PreviousPlayInstanceId != State.PlayInstanceId);
	const bool bMontageChanged = (CurrentMontage != State.MontageTP);

	if (bNewPlaybackInstance || bMontageChanged)
	{
		SimulatedPlay(State);
	}
	else if (PreviousPlayRate == nullptr || !FMath::IsNearlyEqual(*PreviousPlayRate, State.PlayRate))
	{
		SetPlayRateForSlot(State.SlotName, State.PlayRate);
	}

	SimulatedPlayInstanceIds.Add(State.SlotName, State.PlayInstanceId);
	SimulatedPlayRates.Add(State.SlotName, State.PlayRate);
}

void UDZMeshMontageComponent::HandleReplicatedMontageStateRemoved(FName SlotName)
{
	AActor* Owner = GetOwner();
	if (!Owner || Owner->GetLocalRole() != ROLE_SimulatedProxy)
	{
		return;
	}

	StopMontageForSlot(SlotName);
	SimulatedPlayInstanceIds.Remove(SlotName);
	SimulatedPlayRates.Remove(SlotName);
}

USkeletalMeshComponent* UDZMeshMontageComponent::GetTargetMesh() const
{
	AActor* Owner = GetOwner();
	if (!Owner) return nullptr;

	if (ADZDemoCharacter* Character = Cast<ADZDemoCharacter>(Owner))
	{
		const ENetRole LocalRole = Character->GetLocalRole();

		if (LocalRole == ROLE_SimulatedProxy)
		{
			UE_LOG(LogTemp, Verbose, TEXT("DZMeshMontageComponent: SimulatedProxy → TP Mesh"));
			return Character->GetMesh();
		}

		if (USkeletalMeshComponent* FPMesh = Character->GetFirstPersonMesh())
		{
			return FPMesh;
		}

		return Character->GetMesh();
	}

	return nullptr;
}

