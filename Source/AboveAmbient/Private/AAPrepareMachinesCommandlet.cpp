#include "AAPrepareMachinesCommandlet.h"

#include "AAMachineModels.h"
#include "AAMachineRenderer.h"
#include "AboveAmbient.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

UAAPrepareMachinesCommandlet::UAAPrepareMachinesCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UAAPrepareMachinesCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	const FAAMachineModels& Models = FAAMachineModels::Get();
	int32 Ready = 0;
	int32 Changed = 0;
	int32 Failed = 0;
	for (const FName Name : FAAMachineModels::Names())
	{
		const FAAMachineModel* Model = Models.Find(Name);
		if (Model == nullptr)
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AAPrepare: there is no model \"%s\" in Content/Machines"), *Name.ToString());
			++Failed;
			continue;
		}
		for (const FSoftObjectPath& Path : Model->GetMeshPaths())
		{
			UStaticMesh* Mesh = Cast<UStaticMesh>(Path.TryLoad());
			const bool bChange = Mesh && Mesh->GetBodySetup() && Mesh->GetBodySetup()->CollisionTraceFlag == CTF_UseSimpleAsComplex;
			bool bDone = Mesh && AAAMachineRenderer::PrepareTriangles(*Mesh);
			if (bDone && bChange)
			{
				UPackage* Package = Mesh->GetPackage();
				Package->FullyLoad();
				Package->MarkPackageDirty();
				FSavePackageArgs Args;
				Args.TopLevelFlags = RF_Public | RF_Standalone;
				bDone = UPackage::SavePackage(Package, Mesh, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
				++Changed;
			}
			if (!bDone)
			{
				UE_LOG(LogAboveAmbient, Error, TEXT("AAPrepare: %s has no triangles to look at, or could not be saved"), *Path.ToString());
				++Failed;
			}
			Ready += bDone ? 1 : 0;
		}
	}
	UE_LOG(LogAboveAmbient, Display, TEXT("AAPrepare: %d meshes have their triangles, %d of them changed now, %d failed"), Ready, Changed, Failed);
	return Failed == 0 && Ready > 0 ? 0 : 1;
#else
	return 1;
#endif
}
