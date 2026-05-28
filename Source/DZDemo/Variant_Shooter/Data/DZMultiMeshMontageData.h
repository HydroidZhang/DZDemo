// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "DZMultiMeshMontageData.generated.h"

/**
 * 
 */
UCLASS(BlueprintType)
class DZDEMO_API UDZMultiMeshMontageData : public UDataAsset
{
	GENERATED_BODY()
	
public:
	// fp montage
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montage")
	UAnimMontage *MontageFP;
	
	// tp montage
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montage")
	UAnimMontage *MontageTP;
	
	// slot for montage use
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montage")
	FName SlotName = "DefaultSlot";
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Montage")
  	float DefaultPlayRate = 1.0f;
};
