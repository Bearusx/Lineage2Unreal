// Builds a material graph in code (masters, the Landscape material): nodes are created through
// UMaterialEditingLibrary and laid out by it afterwards. Header-only; the user links MaterialEditor.
#pragma once

#include "CoreMinimal.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"

/** Builds one master's graph. Every node is laid out by UMaterialEditingLibrary afterwards. */
class FL2MaterialGraph
{
public:
	explicit FL2MaterialGraph(UMaterial* InMaterial) : Material(InMaterial) {}

	template <typename T>
	T* Make()
	{
		return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass()));
	}

	UMaterialExpression* Mul(UMaterialExpression* A, const TCHAR* AOut, UMaterialExpression* B, const TCHAR* BOut)
	{
		return Binary(Make<UMaterialExpressionMultiply>(), A, AOut, B, BOut);
	}

	UMaterialExpression* Add(UMaterialExpression* A, const TCHAR* AOut, UMaterialExpression* B, const TCHAR* BOut)
	{
		return Binary(Make<UMaterialExpressionAdd>(), A, AOut, B, BOut);
	}

	/** `Out`: the pin of `From` to read; it must carry every channel picked (a VectorParameter's
	 *  default pin is RGB only: use "RGBA" for its alpha). */
	UMaterialExpressionComponentMask* Mask(UMaterialExpression* From, const TCHAR* Out, bool R, bool G, bool B, bool A)
	{
		UMaterialExpressionComponentMask* M = Make<UMaterialExpressionComponentMask>();
		M->R = R;
		M->G = G;
		M->B = B;
		M->A = A;
		Link(From, Out, M, TEXT(""));
		return M;
	}

	UMaterialExpressionVectorParameter* Vector(const TCHAR* Name, FLinearColor Default)
	{
		UMaterialExpressionVectorParameter* P = Make<UMaterialExpressionVectorParameter>();
		P->ParameterName = Name;
		P->DefaultValue = Default;
		return P;
	}

	UMaterialExpressionScalarParameter* Scalar(const TCHAR* Name, float Default)
	{
		UMaterialExpressionScalarParameter* P = Make<UMaterialExpressionScalarParameter>();
		P->ParameterName = Name;
		P->DefaultValue = Default;
		return P;
	}

	UMaterialExpressionTextureSampleParameter2D* Texture(const TCHAR* Name, UTexture* Default, UMaterialExpression* Uv)
	{
		UMaterialExpressionTextureSampleParameter2D* P = Make<UMaterialExpressionTextureSampleParameter2D>();
		P->ParameterName = Name;
		P->Texture = Default;
		P->SamplerType = SAMPLERTYPE_Color;
		Link(Uv, TEXT(""), P, TEXT("UVs"));
		return P;
	}

	void Link(UMaterialExpression* From, const TCHAR* Out, UMaterialExpression* To, const TCHAR* In)
	{
		bOk &= UMaterialEditingLibrary::ConnectMaterialExpressions(From, Out, To, In);
	}

	void Output(UMaterialExpression* From, const TCHAR* Out, EMaterialProperty Property)
	{
		bOk &= UMaterialEditingLibrary::ConnectMaterialProperty(From, Out, Property);
	}

	bool Ok() const { return bOk; }

private:
	UMaterialExpression* Binary(UMaterialExpression* Op, UMaterialExpression* A, const TCHAR* AOut, UMaterialExpression* B,
	                            const TCHAR* BOut)
	{
		Link(A, AOut, Op, TEXT("A"));
		Link(B, BOut, Op, TEXT("B"));
		return Op;
	}

	UMaterial* Material;
	bool bOk = true;
};
