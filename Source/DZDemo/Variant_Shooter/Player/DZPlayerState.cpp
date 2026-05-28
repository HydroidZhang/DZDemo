// Fill out your copyright notice in the Description page of Project Settings.


#include "Variant_Shooter/Player/DZPlayerState.h"
#include "AbilitySystemComponent.h"

ADZPlayerState::ADZPlayerState()
{
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	SetNetUpdateFrequency(100.f);
	AbilitySystemComponent->SetIsReplicated(true);
	// 设置复制模式（最小开销，只复制激活的 GameplayEffect 等）
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
}

UAbilitySystemComponent* ADZPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void ADZPlayerState::BeginPlay()
{
	Super::BeginPlay();
	
}
