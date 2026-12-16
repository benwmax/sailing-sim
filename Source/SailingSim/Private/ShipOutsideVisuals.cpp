// A ship's outside model (docs/frigate-import/): the parts of her export built in the ship's frame, loaded under BoatRoot
// from the table Content/TerrainData/Ships/<Config>.sockets.json and shown by her state. The rig (ShipModelVisuals.cpp)
// then finds the yards and sails among them and moves them; the frames find nothing of theirs here (the wheel and the
// capstan are on their own pivots and stay the frames' to place). Without the table or the hull in the project she is
// drawn from her config as before (-SailingClassicFrigate keeps that for compared stills).
#include "ShipOutside.h"
#include "FleetDeck.h"
#include "SailboatPawn.h"
#include "SailingSim.h"
#include "BenchRunner.h"
#include "CannonBattery.h"
#include "SailingSettings.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace ShipOutside
{
	uint8 StateBit(const FString& Name)
	{
		if (Name == TEXT("underway")) return Underway;
		if (Name == TEXT("action")) return Action;
		if (Name == TEXT("clewed")) return Clewed;
		if (Name == TEXT("anchored")) return Anchored;
		return 0;
	}

	FString TablePath(const FString& ConfigName)
	{
		return FPaths::ProjectContentDir() / TEXT("TerrainData") / TEXT("Ships") / (ConfigName + TEXT(".sockets.json"));
	}

	bool ParseTable(const FString& Json, TArray<FPart>& Out, FString* Error)
	{
		Out.Reset();
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
		{
			if (Error) *Error = TEXT("not json");
			return false;
		}
		const TSharedPtr<FJsonObject>* Meshes = nullptr;
		if (!Root->TryGetObjectField(TEXT("meshes"), Meshes) || !Meshes || !Meshes->IsValid())
		{
			if (Error) *Error = TEXT("no meshes");
			return false;
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Meshes)->Values)
		{
			const TSharedPtr<FJsonObject> M = Pair.Value.IsValid() ? Pair.Value->AsObject() : nullptr;
			if (!M.IsValid()) continue;
			FString Group, Frame, Asset;
			M->TryGetStringField(TEXT("group"), Group);
			M->TryGetStringField(TEXT("frame"), Frame);
			if (Group != TEXT("Outside") || Frame != TEXT("ship")) continue;
			if (!M->TryGetStringField(TEXT("asset"), Asset) || Asset.IsEmpty()) continue;
			FPart P;
			if (!M->TryGetStringField(TEXT("part"), P.Name) || P.Name.IsEmpty())
			{
				int32 Cut = INDEX_NONE;
				P.Name = Pair.Key.FindLastChar(TEXT('_'), Cut) ? Pair.Key.Mid(Cut + 1) : Pair.Key;
			}
			P.Asset = Asset + TEXT(".") + Pair.Key;
			const TSharedPtr<FJsonObject>* Light = nullptr;
			if (M->TryGetObjectField(TEXT("light"), Light) && Light && Light->IsValid()) P.LightAsset = Asset + TEXT("_Light.") + Pair.Key + TEXT("_Light");
			const TArray<TSharedPtr<FJsonValue>>* States = nullptr;
			if (M->TryGetArrayField(TEXT("states"), States) && States)
			{
				P.States = 0;
				for (const TSharedPtr<FJsonValue>& S : *States) P.States |= StateBit(S->AsString());
				if (P.States == 0) P.States = AllStates;   // an unknown word: shown rather than lost
			}
			double Triangles = 0.0;
			if (M->TryGetNumberField(TEXT("triangles"), Triangles)) P.Triangles = int32(Triangles);
			Out.Add(MoveTemp(P));
		}
		Out.Sort([](const FPart& A, const FPart& B) { return A.Name < B.Name; });
		if (Out.Num() == 0 && Error) *Error = TEXT("no outside parts");
		return Out.Num() > 0;
	}

	FString WalkDeckOf(const FString& ExportDeck)
	{
		FString Head = ExportDeck;
		int32 Cut = INDEX_NONE;
		if (Head.FindChar(TEXT('_'), Cut)) Head = Head.Left(Cut);
		if (Head == TEXT("GunDeck")) return TEXT("Gun");
		if (Head == TEXT("BerthDeck")) return TEXT("Berth");
		if (Head == TEXT("Orlop") || Head == TEXT("Hold")) return Head;
		return FString();
	}

	bool ParseDecks(const FString& Json, FDeckTable& Out, FString* Error)
	{
		Out.Copies.Reset();
		Out.Lanterns.Reset();
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
		{
			if (Error) *Error = TEXT("not json");
			return false;
		}
		const TSharedPtr<FJsonObject>* Meshes = nullptr;
		if (!Root->TryGetObjectField(TEXT("meshes"), Meshes) || !Meshes || !Meshes->IsValid())
		{
			if (Error) *Error = TEXT("no meshes");
			return false;
		}
		auto Vec = [](const TSharedPtr<FJsonObject>& O, const TCHAR* Field, int32 N, double* V)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (!O->TryGetArrayField(Field, A) || !A || A->Num() != N) return false;
			for (int32 K = 0; K < N; ++K) V[K] = (*A)[K]->AsNumber();
			return true;
		};
		const TSharedPtr<FJsonObject>* Placed = nullptr;
		if (Root->TryGetObjectField(TEXT("placed"), Placed) && Placed && Placed->IsValid())
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Placed)->Values)
			{
				const TSharedPtr<FJsonObject> P = Pair.Value.IsValid() ? Pair.Value->AsObject() : nullptr;
				if (!P.IsValid()) continue;
				FString Owner, Collection, MeshName;
				P->TryGetStringField(TEXT("owner"), Owner);
				P->TryGetStringField(TEXT("collection"), Collection);
				if (Owner != TEXT("ship") || !P->TryGetStringField(TEXT("mesh"), MeshName)) continue;
				const FString Deck = WalkDeckOf(Collection);
				if (Deck.IsEmpty()) continue;
				const TSharedPtr<FJsonObject>* M = nullptr;
				FString Asset;
				if (!(*Meshes)->TryGetObjectField(MeshName, M) || !M || !M->IsValid() || !(*M)->TryGetStringField(TEXT("asset"), Asset) || Asset.IsEmpty()) continue;
				double L[3] = { 0, 0, 0 }, Q[4] = { 0, 0, 0, 1 }, S[3] = { 1, 1, 1 };
				if (!Vec(P, TEXT("location_cm"), 3, L)) continue;
				Vec(P, TEXT("rotation_xyzw"), 4, Q);
				Vec(P, TEXT("scale"), 3, S);
				FDeckCopy C;
				if (!(*M)->TryGetStringField(TEXT("part"), C.Part) || C.Part.IsEmpty())
				{
					int32 Cut = INDEX_NONE;
					C.Part = MeshName.FindLastChar(TEXT('_'), Cut) ? MeshName.Mid(Cut + 1) : MeshName;
				}
				C.Asset = Asset + TEXT(".") + MeshName;
				C.Deck = Deck;
				// (The export's frame is the game's: X forward, Y to starboard, Z up, cm; the quaternion copies across.)
				C.Transform = FTransform(FQuat(Q[0], Q[1], Q[2], Q[3]).GetNormalized(), FVector(L[0], L[1], L[2]), FVector(S[0], S[1], S[2]));
				Out.Copies.Add(MoveTemp(C));
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* Lights = nullptr;
		if (Root->TryGetArrayField(TEXT("lights"), Lights) && Lights)
		{
			for (const TSharedPtr<FJsonValue>& V : *Lights)
			{
				const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
				if (!O.IsValid()) continue;
				FLantern Lt;
				FString Deck;
				O->TryGetStringField(TEXT("name"), Lt.Name);
				O->TryGetStringField(TEXT("deck"), Deck);
				Lt.Deck = WalkDeckOf(Deck);
				double L[3] = { 0, 0, 0 }, Rgb[3] = { 1, 0.62, 0.3 }, Lumens = 180.0, Radius = 0.0;
				if (Lt.Deck.IsEmpty() || !Vec(O, TEXT("location_cm"), 3, L)) continue;
				Lt.LocationCm = FVector(L[0], L[1], L[2]);
				if (Vec(O, TEXT("colour_rgb"), 3, Rgb)) Lt.Colour = FLinearColor(float(Rgb[0]), float(Rgb[1]), float(Rgb[2]));
				if (O->TryGetNumberField(TEXT("lumens"), Lumens)) Lt.Lumens = float(Lumens);
				if (O->TryGetNumberField(TEXT("radius_cm"), Radius)) Lt.RadiusCm = float(Radius);
				O->TryGetBoolField(TEXT("cast_shadows"), Lt.bCastShadows);
				Out.Lanterns.Add(MoveTemp(Lt));
			}
		}
		return true;
	}

	const FDeckTable* DecksFor(const char* ConfigName)
	{
		static TMap<FString, FDeckTable> Tables;
		const FString Name = UTF8_TO_TCHAR(ConfigName ? ConfigName : "");
		if (FDeckTable* Known = Tables.Find(Name)) return Known;
		FDeckTable& Table = Tables.Add(Name);
		FString Text, Error;
		const FString Path = TablePath(Name);
		if (!FFileHelper::LoadFileToString(Text, *Path, FFileHelper::EHashOptions::None, FILEREAD_Silent)) return &Table;
		if (!ParseDecks(Text, Table, &Error)) SAIL_LOG(Warning, TEXT("Ship deck table %s: %s"), *Path, *Error);
		return &Table;
	}

	FString GroupOf(const FString& PartName)
	{
		// Running_<Group>_<Set|Clewed|Furled>, Blocks_<Group>_<Set|Clewed|Furled>
		TArray<FString> Words;
		PartName.ParseIntoArray(Words, TEXT("_"), true);
		if (Words.Num() != 3 || (Words[0] != TEXT("Running") && Words[0] != TEXT("Blocks"))) return FString();
		if (Words[2] != TEXT("Set") && Words[2] != TEXT("Clewed") && Words[2] != TEXT("Furled")) return FString();
		return Words[1];
	}

	bool CastsShadow(const FString& PartName, EShadowSet Set)
	{
		if (Set == EShadowSet::All) return true;
		static const TCHAR* Hull[] = { TEXT("Skin"), TEXT("Sail_"), TEXT("Mast"), TEXT("Topmast"), TEXT("Topgallant"), TEXT("Yard"),
			TEXT("Bowsprit"), TEXT("Jibboom"), TEXT("SpankerBoom"), TEXT("SpankerGaff") };
		if (Set == EShadowSet::Hull)
		{
			for (const TCHAR* H : Hull) if (PartName.StartsWith(H)) return !PartName.StartsWith(TEXT("MastCoats")) && !PartName.StartsWith(TEXT("BowspritCap"));
			return false;
		}
		static const TCHAR* Small[] = { TEXT("Blocks_"), TEXT("Deadeyes_"), TEXT("PinRails"), TEXT("Nettings"), TEXT("Cable"),
			TEXT("Ratlines_"), TEXT("Running_"), TEXT("LidLanyards"), TEXT("BoatGripes"), TEXT("ShankPainter"), TEXT("SheetPainter"),
			TEXT("SheetLashing"), TEXT("AnchorEyebolts"), TEXT("GripeEyebolts"), TEXT("SheetEyebolts"), TEXT("Figurehead"),
			TEXT("FigureBase"), TEXT("SternCarving"), TEXT("GalleryCarving"), TEXT("TrailCarving"), TEXT("TillerRope") };
		for (const TCHAR* S : Small) if (PartName.StartsWith(S)) return false;
		if (Set == EShadowSet::Bare)
		{
			static const TCHAR* Rigging[] = { TEXT("Rigging_"), TEXT("Stays"), TEXT("Launch"), TEXT("Cutter_"), TEXT("Gig"), TEXT("BoatCradles") };
			for (const TCHAR* R : Rigging) if (PartName.StartsWith(R)) return false;
		}
		return true;
	}

	FString GroupOfSail(const FString& SailName)
	{
		const FString S = SailName.ToLower();
		if (S == TEXT("jib") || S == TEXT("flying_jib") || S == TEXT("fore_topmast_staysail")) return TEXT("Headsails");
		if (S.Contains(TEXT("staysail"))) return TEXT("Staysails");
		if (S.StartsWith(TEXT("spanker"))) return TEXT("Spanker");
		if (S.StartsWith(TEXT("fore"))) return TEXT("Fore");
		if (S.StartsWith(TEXT("main"))) return TEXT("Main");
		if (S.StartsWith(TEXT("mizzen")) || S.StartsWith(TEXT("crossjack"))) return TEXT("Mizzen");
		if (S.StartsWith(TEXT("spritsail"))) return TEXT("Fore");
		return FString();
	}
}

namespace ShipOutsideGame
{
	/** The folder and mesh prefix of a ship's exported model by her config name (ShipRigGame::ModelFolder's twin). */
	FString ModelFolder(const char* ConfigName)
	{
		const FString Name = UTF8_TO_TCHAR(ConfigName ? ConfigName : "");
		if (Name == TEXT("Commonwealth")) return TEXT("Frigate");
		return Name;
	}

	/** The table of a ship's outside parts, read once per config name (no UObjects: safe in a static). */
	const TArray<ShipOutside::FPart>* TableFor(const char* ConfigName)
	{
		static TMap<FString, TArray<ShipOutside::FPart>> Tables;
		const FString Name = UTF8_TO_TCHAR(ConfigName ? ConfigName : "");
		if (TArray<ShipOutside::FPart>* Known = Tables.Find(Name)) return Known->Num() > 0 ? Known : nullptr;
		TArray<ShipOutside::FPart>& Parts = Tables.Add(Name);
		FString Text, Error;
		const FString Path = ShipOutside::TablePath(Name);
		if (!FFileHelper::LoadFileToString(Text, *Path, FFileHelper::EHashOptions::None, FILEREAD_Silent)) return nullptr;
		if (!ShipOutside::ParseTable(Text, Parts, &Error))
		{
			SAIL_LOG(Warning, TEXT("Ship outside table %s: %s"), *Path, *Error);
			Parts.Reset();
			return nullptr;
		}
		return &Parts;
	}

	/** Whether the twins stand in for the heroes: Low and Medium (the Mac gates' Medium 60), or -SailingFrigateLight=1. */
	ShipOutside::EShadowSet ShadowSet()
	{
		FString Arg;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingFrigateShadows="), Arg))
		{
			if (Arg == TEXT("all")) return ShipOutside::EShadowSet::All;
			if (Arg == TEXT("hull")) return ShipOutside::EShadowSet::Hull;
			if (Arg == TEXT("lean")) return ShipOutside::EShadowSet::Lean;
		}
		// Bare (#858, Mac 9294f4ec: helm eye High 43.9 vs 42.5 lean, Medium 60.3 vs 59.1; the helm stills at 17:00 differ only by
		// a few thin rigging lines on the far deck).
		return ShipOutside::EShadowSet::Bare;
	}

	bool UseLight()
	{
		int32 Arg = -1;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingFrigateLight="), Arg)) return Arg != 0;
		const ESailingQuality Q = USailingSettings::Get()->Quality;
		return Q == ESailingQuality::Low || Q == ESailingQuality::Medium;
	}
}

namespace ShipOutsideGame
{
	/** Whether a ship (by config name) is drawn from her exported model: her table, and her hull in the project (the table
	 *  alone, committed with the import, is no model; the skin must be there). -SailingClassicFrigate draws her from her config. */
	bool HasModel(const char* ConfigName)
	{
		if (FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicFrigate")) || !TableFor(ConfigName)) return false;
		const FString Folder = ModelFolder(ConfigName);
		return FPackageName::DoesPackageExist(FString::Printf(TEXT("/Game/Boats/%s/Outside/SM_%s_Skin"), *Folder, *Folder));
	}
}

bool ASailboatPawn::HasShipOutsideModel() const
{
	return Sailing::IsSquareRigged(Boat.GetConfig().Type) && ShipOutsideGame::HasModel(Boat.GetConfig().Name);
}

TArray<FSoftObjectPath> ASailboatPawn::ShipModelAssetPaths(const char* ConfigName)
{
	// Her model loads in stages once she is built: the outside parts (BindShipOutside), then the rig's yards and sails and
	// the frames that are not among them (BindShipRig, BindShipFrames, bound again when the outside parts are on). The same
	// paths, so the showroom can load them all before she is built and every stage binds from resident parts at once
	// (the Boat screen showed her hull, then her yards and sails seconds later, with no "Loading" on her card).
	TArray<FSoftObjectPath> Paths;
	if (!ShipOutsideGame::HasModel(ConfigName)) return Paths;
	const FString Folder = ShipOutsideGame::ModelFolder(ConfigName);
	Paths.Add(FleetDeck::VisibilityPath(Folder));
	const bool bLight = ShipOutsideGame::UseLight();
	TSet<FString> Owned;   // the outside model's parts (ShipOutsideOwns): the rig and the frames leave them to it
	for (const ShipOutside::FPart& P : *ShipOutsideGame::TableFor(ConfigName))
	{
		Owned.Add(P.Name);
		Paths.AddUnique(FSoftObjectPath(bLight && !P.LightAsset.IsEmpty() ? P.LightAsset : P.Asset));
	}
	// A part of the export by its object name, looked for in the folders in order (as the rig and the frames look).
	auto AddPart = [&](const char* Object, std::initializer_list<const TCHAR*> Subs)
	{
		const FString Name = UTF8_TO_TCHAR(Object ? Object : "");
		if (Name.IsEmpty() || Owned.Contains(Name)) return;
		const FString Asset = FString::Printf(TEXT("SM_%s_%s"), *Folder, *Name);
		for (const TCHAR* Sub : Subs)
		{
			const FString Package = FString::Printf(TEXT("/Game/Boats/%s/%s/%s"), *Folder, Sub, *Asset);
			if (FPackageName::DoesPackageExist(Package)) { Paths.AddUnique(FSoftObjectPath(Package + TEXT(".") + Asset)); return; }
		}
	};
	if (const Sailing::FShipRigData* Rig = Sailing::ShipRigFor(ConfigName))
	{
		// (BindShipRig: each spar, and each sail's head and states, from Outside/.)
		for (int32 K = 0; K < Rig->NumSpars; ++K) AddPart(Rig->Spars[K].Name, { TEXT("Outside") });
		for (int32 K = 0; K < Rig->NumSails; ++K)
		{
			const Sailing::FRigSail& S = Rig->Sails[K];
			for (const char* Object : { S.Head, S.Set, S.Clewed, S.Furled }) AddPart(Object, { TEXT("Outside") });
		}
	}
	if (const Sailing::FShipFramesData* Frames = Sailing::ShipFramesFor(ConfigName))
	{
		// (BindShipFrames: ShipRigGame::PartPackage's order, the decks below first for a part exported with them.)
		for (int32 K = 0; K < Frames->NumFrames; ++K)
		{
			const Sailing::FShipFrame& F = Frames->Frames[K];
			if (F.bBelow) AddPart(F.Name, { TEXT("Decks"), TEXT("Outside") });
			else AddPart(F.Name, { TEXT("Outside"), TEXT("Decks") });
		}
	}
	return Paths;
}

bool ASailboatPawn::ShipOutsideOwns(const FString& PartName) const
{
	return bShipOutsideModel && ShipOutsideNames.Contains(PartName);
}

void ASailboatPawn::ClearShipOutside()
{
	for (UStaticMeshComponent* Mesh : ShipOutsideMeshes) if (Mesh) Mesh->DestroyComponent();
	ShipOutsideMeshes.Reset();
	ShipOutsideParts.Reset();
	ShipOutsideNames.Reset();
	ShipOutsidePending.Reset();
	if (ShipOutsideLoad.IsValid()) ShipOutsideLoad->CancelHandle();
	ShipOutsideLoad.Reset();
	bShipOutsideLoaded = false;
	ShipOutsideStateShown = 0;
}

void ASailboatPawn::BindShipOutside()
{
	ClearShipOutside();
	if (!bShipOutsideModel || !BoatRoot) return;
	const TArray<ShipOutside::FPart>* Table = ShipOutsideGame::TableFor(Boat.GetConfig().Name);
	if (!Table) return;
	const bool bLight = ShipOutsideGame::UseLight();
	for (const ShipOutside::FPart& P : *Table)
	{
		FShipOutsidePart Part;
		Part.Name = P.Name;
		Part.States = P.States;
		Part.Group = ShipOutside::GroupOf(P.Name);
		ShipOutsideParts.Add(Part);
		ShipOutsideNames.Add(P.Name);
		ShipOutsidePending.Add(FSoftObjectPath(bLight && !P.LightAsset.IsEmpty() ? P.LightAsset : P.Asset));
	}
	ShipOutsideLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(ShipOutsidePending);
	SAIL_LOG(Log, TEXT("Ship outside %s: %d parts to load (%s)"), UTF8_TO_TCHAR(Boat.GetConfig().Name), ShipOutsidePending.Num(),
		bLight ? TEXT("light twins") : TEXT("heroes"));
}

void ASailboatPawn::UpdateShipOutside(float DeltaSeconds)
{
	using namespace Sailing;
	if (!bShipOutsideModel || ShipOutsideParts.Num() == 0) return;

	// The parts, once loaded: in her frame (BoatRoot, no offset), movable like everything on a boat that sails (a Static
	// component refuses to attach to a movable parent: the PC's first stills had all 244 at the world origin), drawn and
	// shadowed (the small fittings not: ShipOutside::CastsShadow), no collision. Then the rig and the frames bind again, to find the yards and sails among them.
	if (!bShipOutsideLoaded && ShipOutsideLoad.IsValid() && ShipOutsideLoad->HasLoadCompleted())
	{
		int32 Missing = 0, Unshadowed = 0;
		const ShipOutside::EShadowSet Shadows = ShipOutsideGame::ShadowSet();
		static SailingArgs::FCachedFlag FrigateDFArg(TEXT("SailingFrigateDF"));
		for (int32 K = 0; K < ShipOutsidePending.Num() && K < ShipOutsideParts.Num(); ++K)
		{
			UStaticMesh* Asset = Cast<UStaticMesh>(ShipOutsidePending[K].ResolveObject());
			if (!Asset) { ++Missing; continue; }
			UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
			Mesh->SetupAttachment(BoatRoot.Get());
			Mesh->SetStaticMesh(Asset);
			Mesh->SetCustomPrimitiveDataFloat(0, 1.f);
			if (ShipOutsideParts[K].Name == TEXT("SparDeck"))
			{
				const FleetDeck::FProjection Deck(*Asset);
				for (int32 I = 0; I < Mesh->GetNumMaterials(); ++I) Deck.Apply(Mesh->CreateDynamicMaterialInstance(I));
			}
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCanEverAffectNavigation(false);
			if (!ShipOutside::CastsShadow(ShipOutsideParts[K].Name, Shadows)) { Mesh->SetCastShadow(false); ++Unshadowed; }
			// Thin parts out of the distance fields too (#858: at her helm the global distance field's "Update Movable" took
			// 0.7 ms, re-marked each frame as she moves; a block or a shroud is below its voxel anyway). -SailingFrigateDF keeps them.
			const FString& Name = ShipOutsideParts[K].Name;
			if (!FrigateDFArg.Get() && (!ShipOutside::CastsShadow(Name, ShipOutside::EShadowSet::Lean) || Name.StartsWith(TEXT("Rigging_")) || Name.StartsWith(TEXT("Stays"))))
				Mesh->bAffectDistanceFieldLighting = false;
			Mesh->RegisterComponent();
			ShipOutsideMeshes.Add(Mesh);
			ShipOutsideParts[K].Mesh = Mesh;
		}
		bShipOutsideLoaded = true;
		ShipOutsideStateShown = 0;
		SAIL_LOG(Log, TEXT("Ship outside %s: %d parts on the boat, %d did not load, %d cast no shadow"), UTF8_TO_TCHAR(Boat.GetConfig().Name),
			ShipOutsideMeshes.Num(), Missing, Unshadowed);
		BindShipRig();
		BindShipFrames();
	}
	if (!bShipOutsideLoaded) return;

	// Her state: the guns run out (any gun past loading on its way out or back) is action, else underway; each rig
	// group's running rigging and blocks follow its sails (set while any is set, clewed while any is, else furled).
	bool bAction = false;
	if (ShipBattery)
	{
		for (const FGun& G : ShipBattery->GetBattery().Guns())
		{
			if (G.State == EGunState::OpeningLid || G.State == EGunState::RunningOut || G.State == EGunState::Ready || G.State == EGunState::Lock
				|| G.State == EGunState::Recoil || G.State == EGunState::Spent || G.State == EGunState::RunningIn) { bAction = true; break; }
		}
	}
	const uint8 ShipState = bAction ? ShipOutside::Action : ShipOutside::Underway;
	uint8 GroupStates[8] = {};
	static const TCHAR* Groups[7] = { TEXT("Fore"), TEXT("Main"), TEXT("Mizzen"), TEXT("Spanker"), TEXT("Headsails"), TEXT("Staysails"), TEXT("Spritsail") };
	if (ShipRig)
	{
		for (int32 G = 0; G < 7; ++G)
		{
			const FString Want = Groups[G] == FString(TEXT("Spritsail")) ? TEXT("Fore") : Groups[G];
			bool bAnySet = false, bAnyClewed = false, bAny = false;
			for (int32 K = 0; K < ShipRig->NumSails; ++K)
			{
				if (ShipOutside::GroupOfSail(UTF8_TO_TCHAR(ShipRig->Sails[K].Name)) != Want) continue;
				bAny = true;
				const ESailShown Shown = ShipRigPose.GetShown(K);
				bAnySet |= Shown == ESailShown::Set;
				bAnyClewed |= Shown == ESailShown::Clewed;
			}
			GroupStates[G] = !bAny ? ShipState : (bAnySet ? ShipState : (bAnyClewed ? ShipOutside::Clewed : ShipOutside::Anchored));
		}
	}
	else
	{
		for (int32 G = 0; G < 7; ++G) GroupStates[G] = ShipState;
	}
	// Changed only when a state did (a key of the eight): the rig's own parts (Sail_*) are its to show.
	uint32 Key = ShipState;
	for (int32 G = 0; G < 7; ++G) Key |= uint32(GroupStates[G]) << (4 * (G + 1));
	if (Key == ShipOutsideStateShown) return;
	ShipOutsideStateShown = Key;
	for (const FShipOutsidePart& Part : ShipOutsideParts)
	{
		UStaticMeshComponent* Mesh = Part.Mesh.Get();
		if (!Mesh || Part.States == ShipOutside::AllStates || Part.Name.StartsWith(TEXT("Sail_"))) continue;
		uint8 State = ShipState;
		for (int32 G = 0; G < 7; ++G) if (Part.Group == Groups[G]) { State = GroupStates[G]; break; }
		const bool bShow = (Part.States & State) != 0;
		if (Mesh->IsVisible() != bShow) Mesh->SetVisibility(bShow);
	}
}
