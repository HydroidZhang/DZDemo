// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "DZMeshMontageComponent.generated.h"

class UAnimInstance;
class UAnimMontage;
class USkeletalMeshComponent;
class UDZMultiMeshMontageData;
class UDZMeshMontageComponent;

DECLARE_MULTICAST_DELEGATE_ThreeParams(FDZMontageEndedSignature, FName, UAnimMontage*, bool);

/** 本地运行时状态（不复制，记录实际播放实例） */
USTRUCT()
struct FDZMontageRuntimeData
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UAnimMontage> Montage = nullptr;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Mesh = nullptr;

	UPROPERTY()
	TObjectPtr<UAnimInstance> AnimInstance = nullptr;

	UPROPERTY()
	float PlayRate = 1.0f;

	UPROPERTY()
	bool bUsingTPMesh = false;
};

/** FastArray 单项：复制给模拟端的 TP 蒙太奇状态 */
USTRUCT()
struct FDZRepMontageItem : public FFastArraySerializerItem
{
	GENERATED_BODY()

	/** 第三人称蒙太奇（供模拟端播放） */
	UPROPERTY()
	TObjectPtr<UAnimMontage> MontageTP = nullptr;

	/** 逻辑槽位名，与 DZMultiMeshMontageData::SlotName 一致 */
	UPROPERTY()
	FName SlotName = NAME_None;

	UPROPERTY()
	float PlayRate = 1.f;

	/** 同一槽位每次重新播放时递增，用于让模拟端识别“新的一次播放” */
	UPROPERTY()
	int32 PlayInstanceId = 0;
};

/** FastArray 容器：负责把新增/变更/移除映射为模拟端播放事件 */
USTRUCT()
struct FDZRepMontageArray : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FDZRepMontageItem> Items;

	UDZMeshMontageComponent* OwnerComponent = nullptr;

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FDZRepMontageItem, FDZRepMontageArray>(Items, DeltaParms, *this);
	}

	void PostReplicatedAdd(const TArrayView<int32> AddedIndices, int32 FinalSize);
	void PostReplicatedChange(const TArrayView<int32> ChangedIndices, int32 FinalSize);
	void PreReplicatedRemove(const TArrayView<int32> RemovedIndices, int32 FinalSize);

	FDZRepMontageItem* FindBySlot(FName SlotName);
	const FDZRepMontageItem* FindBySlot(FName SlotName) const;
};

template<>
struct TStructOpsTypeTraits<FDZRepMontageArray> : public TStructOpsTypeTraitsBase2<FDZRepMontageArray>
{
	enum
	{
		WithNetDeltaSerializer = true,
	};
};

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class DZDEMO_API UDZMeshMontageComponent : public UActorComponent
{
	GENERATED_BODY()

	friend struct FDZRepMontageArray;

public:
	UDZMeshMontageComponent();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

public:
	// 播放指定槽位的蒙太奇（自动选择 FP/TP；服务器同时更新复制状态）
	void PlayMontageForSlot(UDZMultiMeshMontageData* Data, float PlayRate = 1.0f, FName StartSection = NAME_None);

	// 停止某一槽位的蒙太奇
	void StopMontageForSlot(FName SlotName, float BlendOutTime = 0.2f);

	// 停止所有槽位
	void StopAllMontages(float BlendOutTime = 0.2f);

	// 设置某槽位播放速率（用于预测回滚）
	void SetPlayRateForSlot(FName SlotName, float NewPlayRate);

	// 获取某槽位当前蒙太奇实例
	UAnimMontage* GetActiveMontageForSlot(FName SlotName) const;

	FDZMontageEndedSignature& OnMontageEnded() { return MontageEndedDelegate; }

	// [TODO] 暂停、恢复、获取播放位置等

private:
	USkeletalMeshComponent* GetTargetMesh() const;

	/** 服务器更新复制槽位状态（播放时调用） */
	void ServerUpdateRepState(UDZMultiMeshMontageData* Data, float InPlayRate);

	/** 服务器清除复制槽位状态（停止时调用） */
	void ServerClearRepState(FName SlotName);

	/** 模拟端：根据复制状态在 TP Mesh 上播放蒙太奇 */
	void SimulatedPlay(const FDZRepMontageItem& State);

	/** 绑定局部 ended 回调（PlayMontageForSlot 和 SimulatedPlay 共用的逻辑提取） */
	void BindMontageEndedDelegate(UAnimInstance* AnimInstance, UAnimMontage* Montage, FName SlotName);

	void HandleReplicatedMontageStateChanged(const FDZRepMontageItem& State);
	void HandleReplicatedMontageStateRemoved(FName SlotName);

private:
	/** 本地运行态（不复制） */
	UPROPERTY()
	TMap<FName, FDZMontageRuntimeData> ActiveMontageStates;

	/** 复制给模拟端的蒙太奇状态（仅服务器写入） */
	UPROPERTY(Replicated)
	FDZRepMontageArray RepMontageStates;

	/** 模拟端最近一次收到的播放实例号，用于区分“重播”与“纯调速” */
	UPROPERTY(Transient)
	TMap<FName, int32> SimulatedPlayInstanceIds;

	/** 模拟端最近一次收到的复制播放速率 */
	UPROPERTY(Transient)
	TMap<FName, float> SimulatedPlayRates;

	FDZMontageEndedSignature MontageEndedDelegate;
};
