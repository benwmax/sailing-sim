#include "Gallery.h"
#include "SailingGameMode.h"
#include "SailingSettings.h"
#include "SailingSim.h"
#include "UI/SailCatalog.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

namespace SailGallery
{
	namespace
	{
		/** The folder table (the only hand-written part): folder, category, default tags. */
		struct FFolderRule
		{
			const TCHAR* Folder;
			const TCHAR* Category;
			const TCHAR* Tag;
		};
		const FFolderRule Rules[] = {
			{ TEXT("/Game/Boats/Veyrholm69/Deck"), TEXT("Deck hardware"), TEXT("Veyrholm 69") },
			{ TEXT("/Game/Boats/Veyrholm69/Cabin"), TEXT("Cabin fittings"), TEXT("Veyrholm 69") },
			{ TEXT("/Game/Boats/HR69"), TEXT("Deck hardware"), TEXT("Veyrholm 69") },
			{ TEXT("/Game/Boats/C22Hero/Details/Sails"), TEXT("Sails"), TEXT("Weekender 22") },
			{ TEXT("/Game/Boats/Bluebonnet/Details/Sails"), TEXT("Sails"), TEXT("Bluebonnet") },
			{ TEXT("/Game/Boats/C22Hero/Details/Deck"), TEXT("Deck hardware"), TEXT("Weekender 22") },
			{ TEXT("/Game/Boats/C22Hero/Details/Cabin"), TEXT("Cabin fittings"), TEXT("Weekender 22") },
			{ TEXT("/Game/Boats/Bluebonnet/Details/Deck"), TEXT("Deck hardware"), TEXT("Bluebonnet") },
			{ TEXT("/Game/Boats/Bluebonnet/Details/Cabin"), TEXT("Cabin fittings"), TEXT("Bluebonnet") },
			{ TEXT("/Game/Boats/Kit"), TEXT("Deck hardware"), TEXT("Hero detail") },
			{ TEXT("/Game/World/Houses"), TEXT("Houses & docks"), nullptr },
			{ TEXT("/Game/World/Trees"), TEXT("Trees"), nullptr },
			{ TEXT("/Game/World/Props"), TEXT("Rocks & plants"), nullptr },
			{ TEXT("/Game/World/Navaids"), TEXT("Buoys & marks"), nullptr },
			{ TEXT("/Game/World/Vessels"), TEXT("Other vessels"), nullptr },
			{ TEXT("/Game/World/Landmarks"), TEXT("Landmarks"), nullptr },
			{ TEXT("/Game/World/Vehicles"), TEXT("Cars & trucks"), nullptr },
			{ TEXT("/Game/Crew/Gear"), TEXT("Crew gear"), nullptr },
		};

		/** Display names and descriptions where splitting the asset name isn't enough (optional; add lines freely). */
		struct FNameRule
		{
			const TCHAR* Asset;
			const TCHAR* Name;
			const TCHAR* Description;
		};
		const FNameRule Names[] = {
			{ TEXT("SM_C22Hero_Mainsail"), TEXT("Weekender 22 mainsail"), TEXT("Crosscut Dacron with three short battens and a single reef.") },
			{ TEXT("SM_C22Hero_Genoa"), TEXT("Weekender 22 genoa"), TEXT("Crosscut panels and the stitched surround of the clear window.") },
			{ TEXT("SM_C22Hero_TackPatch"), TEXT("Weekender 22 tack patch"), TEXT("Layered Dacron with load tapes fanning out from the tack.") },
			{ TEXT("SM_C22Hero_BattenPocket"), TEXT("Weekender 22 batten pocket"), TEXT("The lowest pocket, its stitched stop and cover flap.") },
			{ TEXT("SM_Bluebonnet_Mainsail"), TEXT("Bluebonnet mainsail"), TEXT("Vertical cotton cloths, four short battens and two reef bands.") },
			{ TEXT("SM_Bluebonnet_Genoa"), TEXT("Bluebonnet genoa"), TEXT("Overlapping headsail in cream cotton duck.") },
			{ TEXT("SM_Bluebonnet_ClewPatch"), TEXT("Bluebonnet clew patch"), TEXT("Stepped reinforcement at the loaded corner of the main.") },
			{ TEXT("SM_Bluebonnet_ClothSeam"), TEXT("Bluebonnet panel seam"), TEXT("A folded overlap between two 18-inch cotton cloths.") },
			{ TEXT("SM_Landmark_NotreDameGarde"), TEXT("Notre-Dame de la Garde"), TEXT("Marseille's basilica on its hill above the Vieux-Port") },
			{ TEXT("SM_Veyrholm_VHFAndBreakerPanel"), TEXT("VHF and breaker panel"), TEXT("Radio handset, coiled cord and switch bank") },
			{ TEXT("SM_Veyrholm_HelmPedestal"), TEXT("Starboard helm pedestal"), TEXT("Plotter, throttle and twin thruster joysticks") },
			{ TEXT("SM_Veyrholm_PortHelmPedestal"), TEXT("Port helm pedestal"), TEXT("Plotter, wind instrument and sail control banks") },
			{ TEXT("SM_Veyrholm_InstrumentRepeaters"), TEXT("Instrument repeaters"), TEXT("Five repeaters and a chart plotter above the companionway") },
			{ TEXT("SM_Veyrholm_CockpitTable"), TEXT("Folding cockpit table"), TEXT("Two hinged leaves and a compass in the starboard table") },
			{ TEXT("SM_Veyrholm_WhippedFigureEight"), TEXT("Figure-eight stopper knot"), TEXT("Braided sheet with a whipped tail") },
			{ TEXT("SM_Veyrholm_MainsheetEyeSplice"), TEXT("Mainsheet eye splice"), TEXT("Seized throat and tapered bury at the lower block") },
			{ TEXT("SM_Veyrholm_GelcoatRubbingStrake"), TEXT("Gelcoat rubbing strake"), TEXT("Swept fiberglass molding with a half-round stainless steel wear strip") },
			{ TEXT("SM_Veyrholm_HullOutlet"), TEXT("Hull outlet"), TEXT("Recessed through-hull fitting with rolled stainless throat and bedding gasket") },
			{ TEXT("SM_Veyrholm_CentreWindscreen"), TEXT("Center windshield"), TEXT("Opening windscreen with inside support stays and locking levers") },
			{ TEXT("SM_Veyrholm_ForwardCabinLight"), TEXT("Forward cabin window"), TEXT("Hinged tinted pane and compression latches facing the foredeck") },
			{ TEXT("SM_Veyrholm_WindscreenPane"), TEXT("Windshield corner pane"), TEXT("Clear windscreen, gasket and a pale inner frame") },
			{ TEXT("SM_Veyrholm_WiperLink"), TEXT("Wiper arm"), TEXT("Pantograph link with pivot and drive pin") },
			{ TEXT("SM_Veyrholm_WiperBlade"), TEXT("Wiper blade"), TEXT("Parallel carrier and rubber wiping edge") },
			{ TEXT("SM_Veyrholm_WindscreenWiper"), TEXT("Windshield wiper"), TEXT("Paired arms, pivot bolts, stainless carrier and rubber blade") },
			{ TEXT("SM_Veyrholm_OpeningPort"), TEXT("Opening port frame"), TEXT("Hinged vent insert with a compression seal and twin locking dogs") },
			{ TEXT("SM_Veyrholm_SlidingRoofLight"), TEXT("Sliding roof hatch"), TEXT("Smoked overhead pane, guides and inside pull") },
			{ TEXT("SM_Veyrholm_PortlightReveal"), TEXT("Portlight reveal"), TEXT("Rolled gelcoat edge and recessed black seal around a hull window") },
			{ TEXT("SM_Veyrholm_CockpitCoaming"), TEXT("Cockpit coaming"), TEXT("Molded fiberglass ledge and inside radius above the cockpit seats") },
			{ TEXT("SM_Veyrholm_HardtopDripEdge"), TEXT("Hardtop drip edge"), TEXT("Curved gelcoat lip with a drainage groove underneath") },
			{ TEXT("SM_Veyrholm_FurlingMainsail"), TEXT("Furling mainsail"), TEXT("Vertical battens, draft stripes and a sun cover at the clew") },
			{ TEXT("SM_Veyrholm_FurlingJib"), TEXT("Furling jib"), TEXT("Short batten pockets parallel to the forestay and UV protection along the edges") },
			{ TEXT("SM_Veyrholm_SailClewReinforcement"), TEXT("Sail clew reinforcement"), TEXT("Overlapping corner patches and radial webbing") },
			{ TEXT("SM_Veyrholm_BattenPocket"), TEXT("Batten pocket"), TEXT("Raised insert, stitched edges and a reinforced end flap") },
			{ TEXT("SM_Veyrholm_SailclothPanelSeam"), TEXT("Sailcloth panel seam"), TEXT("Woven taffeta and two rows of zigzag stitching across a panel overlap") },
			{ TEXT("SM_Veyrholm_HalyardCoil"), TEXT("Halyard coil"), TEXT("Flecked double braid hanging at the mast") },
			{ TEXT("SM_Veyrholm_PrimaryWinch"), TEXT("Primary winch"), TEXT("Four turns of the genoa sheet, self-tailer and coil") },
			{ TEXT("SM_Veyrholm_Gooseneck"), TEXT("Gooseneck"), TEXT("Mast bracket, vertical pin and boom clevis") },
			{ TEXT("SM_Veyrholm_LaundryStack"), TEXT("Stacked washer and dryer"), TEXT("Laundry in the port passage") },
			{ TEXT("SM_Veyrholm_OwnerBerth"), TEXT("Owner’s berth"), TEXT("Split mattress, reading lamps and folded coverlet") },
			{ TEXT("SM_HR69_Transom"), TEXT("Closed transom"), TEXT("Garage door and detachable stern lifelines") },
			{ TEXT("SM_HR69_SwimPlatform"), TEXT("Swim platform"), TEXT("Open tender garage with boarding ladder and hydraulic rams") },
			{ TEXT("SM_Veyrholm_BowRollerAndAnchor"), TEXT("Ground tackle"), TEXT("Anchor, bow roller, chain and electric windlass") },
			{ TEXT("SM_HR69_Traveler"), TEXT("Mainsheet traveller car"), TEXT("Sliding car with a swivel eye and end caps") },
			{ TEXT("SM_HR69_SheetBlock"), TEXT("Upper mainsheet block"), TEXT("Twin sheaves at the boom") },
			{ TEXT("SM_HR69_ReturnBlock"), TEXT("Lower mainsheet block"), TEXT("Traveller return block with a becket") },
			{ TEXT("SM_HR69_Wheel"), TEXT("Helm wheel"), TEXT("Five pairs of stainless spokes and a stitched suede rim") },
			{ TEXT("SM_HR69_Boom"), TEXT("Boom and hydraulic vang"), TEXT("Moving boom assembly with outhaul") },
			{ TEXT("SM_HR69_Mast"), TEXT("Cruising mast"), TEXT("Three pairs of swept spreaders and masthead crane") },
			{ TEXT("SM_HR69_Rudder"), TEXT("Spade rudder"), TEXT("One of two canted blades") },
			{ TEXT("SM_CrewPFD"), TEXT("Life jacket"), TEXT("The crew's inflatable vest (Tools/blender/build_crew_gear.py)") },
			{ TEXT("SM_CrewCap"), TEXT("Cap"), TEXT("The crew's cap") },
			{ TEXT("SM_HouseNear_Dock"), TEXT("Private dock"), TEXT("A near-shore house's dock") },
		};

		bool StartsWithFolder(const FString& Path, const TCHAR* Folder)
		{
			return Path == Folder || Path.StartsWith(FString(Folder) + TEXT("/"));
		}

		/** "HornCleat" -> "Horn cleat", "Block29" -> "Block 29", "Buoy_Can" -> "Buoy can". */
		FString SplitWords(const FString& S)
		{
			FString Spaced;
			for (int32 I = 0; I < S.Len(); ++I)
			{
				const TCHAR C = S[I], P = I > 0 ? S[I - 1] : TCHAR(0);
				if (C == TEXT('_')) { Spaced += TEXT(' '); continue; }
				const bool bBreak = I > 0 && P != TEXT('_') && ((FChar::IsUpper(C) && FChar::IsLower(P)) || (FChar::IsDigit(C) && FChar::IsAlpha(P)) || (FChar::IsAlpha(C) && FChar::IsDigit(P)));
				if (bBreak) Spaced += TEXT(' ');
				Spaced += C;
			}
			// Sentence case: the first letter stays, the rest of the words go lower case (acronyms of two or more capitals stay).
			TArray<FString> Words;
			Spaced.ParseIntoArrayWS(Words);
			for (int32 W = 1; W < Words.Num(); ++W)
			{
				// (FString's == ignores case: compare case-sensitively.)
				const bool bAcronym = Words[W].Len() > 1 && Words[W].ToUpper().Equals(Words[W], ESearchCase::CaseSensitive) && !Words[W].IsNumeric();
				if (!bAcronym) Words[W] = Words[W].ToLower();
			}
			return FString::Join(Words, TEXT(" "));
		}

		bool TwinOf(const FString& Name, FString& OutBase, bool& bLight)
		{
			if (Name.EndsWith(TEXT("_Light"))) { OutBase = Name.LeftChop(6); bLight = true; return true; }
			if (Name.EndsWith(TEXT("_Far"))) { OutBase = Name.LeftChop(4); bLight = false; return true; }
			return false;
		}

		FSoftObjectPath PathOf(const FAssetRef& A) { return FSoftObjectPath(A.PackagePath + TEXT("/") + A.AssetName + TEXT(".") + A.AssetName); }
	}

	const TArray<FString>& Categories()
	{
		static const TArray<FString> C = { TEXT("Boats"), TEXT("Deck hardware"), TEXT("Cabin fittings"), TEXT("Sails"), TEXT("Houses & docks"), TEXT("Trees"), TEXT("Rocks & plants"),
			TEXT("Buoys & marks"), TEXT("Other vessels"), TEXT("Landmarks"), TEXT("Cars & trucks"), TEXT("Crew gear"), TEXT("Other") };
		return C;
	}

	const TArray<FString>& RootFolders()
	{
		static const TArray<FString> R = { TEXT("/Game/Boats"), TEXT("/Game/World"), TEXT("/Game/Crew/Gear") };
		return R;
	}

	bool IsExcluded(const FString& PackagePath, const FString& AssetName)
	{
		// Show standalone moving parts in place. The composite hull, glass
		// and interior are represented by the boat and its individual fittings.
		if (PackagePath == TEXT("/Game/Boats/HR69"))
		{
			if (!AssetName.StartsWith(TEXT("SM_HR69_"))) return true;
			for (const FNameRule& N : Names) if (AssetName == N.Asset) return false;
			return true;
		}
		// Baked terrain and marina tiles, the far ring's tiles, and the boats' part folders (boats come whole, from the fleet).
		static const TCHAR* Out[] = { TEXT("/Game/World/Baked"), TEXT("/Game/World/Far"), TEXT("/Game/Boats/J22"), TEXT("/Game/Boats/J22Hero"),
			TEXT("/Game/Boats/Sunfish"), TEXT("/Game/Boats/ILCA7"), TEXT("/Game/Boats/Catalina22"), TEXT("/Game/Boats/Catalina30"),
			TEXT("/Game/Boats/Hobie16"), TEXT("/Game/Boats/Corsair880"), TEXT("/Game/Boats/Lagoon42"), TEXT("/Game/Boats/Maxi"), TEXT("/Game/Boats/HR69"),
			TEXT("/Game/Boats/Materials") };
		for (const TCHAR* F : Out) if (StartsWithFolder(PackagePath, F)) return true;
		return false;
	}

	FString CategoryFor(const FString& PackagePath, const FString& AssetName, TArray<FString>& OutTags)
	{
		for (const FFolderRule& R : Rules)
		{
			if (!StartsWithFolder(PackagePath, R.Folder)) continue;
			if (R.Tag) OutTags.AddUnique(R.Tag);
			if (AssetName.StartsWith(TEXT("SM_HouseNear_"))) OutTags.AddUnique(TEXT("Near shore"));
			else if (AssetName.StartsWith(TEXT("SM_House_"))) OutTags.AddUnique(TEXT("Far shore"));
			return R.Category;
		}
		return TEXT("Other");
	}

	FString DisplayName(const FString& AssetName, FString* OutDescription)
	{
		for (const FNameRule& N : Names)
		{
			if (AssetName == N.Asset)
			{
				if (OutDescription) *OutDescription = N.Description;
				return N.Name;
			}
		}
		FString S = AssetName;
		S.RemoveFromStart(TEXT("SM_"));
		for (const TCHAR* Prefix : { TEXT("C22Hero_"), TEXT("Kit_"), TEXT("Veyrholm_"), TEXT("HouseNear_"), TEXT("House_"), TEXT("Landmark_"), TEXT("Vessel_") }) if (S.RemoveFromStart(Prefix)) break;
		// A numbered shape (_0, _1) counts from 1.
		int32 Under = INDEX_NONE;
		if (S.FindLastChar(TEXT('_'), Under) && Under + 1 < S.Len() && S.Mid(Under + 1).IsNumeric())
		{
			S = S.Left(Under) + TEXT(" ") + FString::FromInt(FCString::Atoi(*S.Mid(Under + 1)) + 1);
		}
		return SplitWords(S);
	}

	TArray<FGalleryItem> BuildIndex(const TArray<FAssetRef>& Meshes, int32* OutOther)
	{
		TArray<FGalleryItem> Items;
		TMap<FString, int32> ByBase;   // package path / asset name -> item
		TArray<const FAssetRef*> Twins;
		for (const FAssetRef& A : Meshes)
		{
			if (IsExcluded(A.PackagePath, A.AssetName)) continue;
			FString Base;
			bool bLight = false;
			if (TwinOf(A.AssetName, Base, bLight)) { Twins.Add(&A); continue; }
			FGalleryItem I;
			I.Mesh = PathOf(A);
			I.Key = I.Mesh.ToString();
			I.Folder = A.PackagePath;
			I.Category = CategoryFor(A.PackagePath, A.AssetName, I.Tags);
			I.Name = DisplayName(A.AssetName, &I.Description);
			I.bHero = I.Category == TEXT("Deck hardware") || I.Category == TEXT("Cabin fittings");
			if (I.bHero) I.Tags.AddUnique(TEXT("Hero detail"));
			ByBase.Add(A.PackagePath / A.AssetName, Items.Add(I));
		}
		for (const FAssetRef* T : Twins)
		{
			FString Base;
			bool bLight = false;
			TwinOf(T->AssetName, Base, bLight);
			if (const int32* At = ByBase.Find(T->PackagePath / Base))
			{
				FGalleryItem& I = Items[*At];
				(bLight ? I.Light : I.Far) = PathOf(*T);
				I.Tags.AddUnique(bLight ? TEXT("Has light version") : TEXT("Has far version"));
			}
			else
			{
				// A twin without its base is listed on its own.
				FGalleryItem I;
				I.Mesh = PathOf(*T);
				I.Key = I.Mesh.ToString();
				I.Folder = T->PackagePath;
				I.Category = CategoryFor(T->PackagePath, T->AssetName, I.Tags);
				I.Name = DisplayName(T->AssetName, &I.Description);
				Items.Add(I);
			}
		}
		// Show whole boats under the same names as the fleet selector.
		for (const SailCatalog::FBoat& B : SailCatalog::Boats())
		{
			FGalleryItem I;
			I.Key = FString::Printf(TEXT("Boat:%d"), B.Type);
			I.BoatType = B.Type;
			I.Name = B.Name;
			I.Description = B.Description;
			I.Category = TEXT("Boats");
			I.Folder = TEXT("/Game/Boats");
			I.Tags.Add(B.bDinghy ? TEXT("Dinghy") : B.bMultihull ? TEXT("Multihull") : TEXT("Keelboat"));
			if (B.Type == 0) { I.Tags.Add(TEXT("Lesson boat")); I.Tags.Add(TEXT("Hero detail")); I.bHero = true; }
			Items.Add(I);
		}
		const TArray<FString>& Order = Categories();
		Items.Sort([&Order](const FGalleryItem& A, const FGalleryItem& B)
		{
			const int32 CA = Order.IndexOfByKey(A.Category), CB = Order.IndexOfByKey(B.Category);
			if (CA != CB) return CA < CB;
			if (A.BoatType != B.BoatType) return A.BoatType < B.BoatType;
			return A.Name < B.Name;
		});
		if (OutOther) *OutOther = Items.FilterByPredicate([](const FGalleryItem& I) { return I.Category == TEXT("Other"); }).Num();
		return Items;
	}

	TArray<FGalleryItem> ScanRegistry()
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
#if WITH_EDITOR
		// Both the menu and the command-line turntable may open before an uncooked
		// game's initial asset scan finishes. Packaged builds have a complete index.
		if (Registry.IsLoadingAssets()) Registry.WaitForCompletion();
		Registry.ScanPathsSynchronous(RootFolders(), false);
#endif
		FARFilter Filter;
		Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
		for (const FString& F : RootFolders()) Filter.PackagePaths.Add(FName(*F));
		Filter.bRecursivePaths = true;
		TArray<FAssetData> Found;
		Registry.GetAssets(Filter, Found);
		TArray<FAssetRef> Refs;
		for (const FAssetData& D : Found) Refs.Add({ D.PackagePath.ToString(), D.AssetName.ToString() });
		int32 Other = 0;
		TArray<FGalleryItem> Items = BuildIndex(Refs, &Other);
		TSet<FString> Used;
		for (const FGalleryItem& I : Items) Used.Add(I.Category);
		SAIL_LOG(Display, TEXT("Gallery index: %d assets, %d categories, %d in Other (%d meshes in the registry)"), Items.Num(), Used.Num(), Other, Found.Num());
		return Items;
	}

	bool Matches(const FGalleryItem& Item, const FString& Search, const FString& Category, const TArray<FString>& Tags)
	{
		if (!Category.IsEmpty() && Category != TEXT("All") && Item.Category != Category) return false;
		for (const FString& T : Tags) if (!Item.Tags.Contains(T)) return false;
		TArray<FString> Words;
		Search.ParseIntoArrayWS(Words);
		const FString Hay = (Item.Name + TEXT(" ") + Item.Folder + TEXT(" ") + Item.Category + TEXT(" ") + FString::Join(Item.Tags, TEXT(" ")) + TEXT(" ") + Item.Key).ToLower();
		for (const FString& W : Words) if (!Hay.Contains(W.ToLower())) return false;
		return true;
	}

	const FGalleryItem* Find(const TArray<FGalleryItem>& Items, const FString& KeyOrPath)
	{
		for (const FGalleryItem& I : Items)
		{
			if (I.Key == KeyOrPath || I.Mesh.GetLongPackageName() == KeyOrPath || I.Name == KeyOrPath) return &I;
		}
		return nullptr;
	}

	FGraphicsSnapshot FGraphicsSnapshot::Capture()
	{
		const USailingSettings* S = USailingSettings::Get();
		FGraphicsSnapshot G;
		G.Quality = uint8(S->Quality);
		G.ResolutionScale = S->ResolutionScale;
		G.AntiAliasing = S->AntiAliasing;
		G.ShadowQuality = S->ShadowQuality;
		G.LightingQuality = S->LightingQuality;
		G.ReflectionQuality = S->ReflectionQuality;
		G.CloudQuality = S->CloudQuality;
		G.WaterQuality = S->WaterQuality;
		G.FoliageQuality = S->FoliageQuality;
		G.ViewDistanceQuality = S->ViewDistanceQuality;
		G.MotionBlur = S->MotionBlur;
		G.bCinematicLook = S->bCinematicLook;
		return G;
	}

	bool FGraphicsSnapshot::operator==(const FGraphicsSnapshot& O) const
	{
		return Quality == O.Quality && ResolutionScale == O.ResolutionScale && AntiAliasing == O.AntiAliasing && ShadowQuality == O.ShadowQuality
			&& LightingQuality == O.LightingQuality && ReflectionQuality == O.ReflectionQuality && CloudQuality == O.CloudQuality
			&& WaterQuality == O.WaterQuality && FoliageQuality == O.FoliageQuality && ViewDistanceQuality == O.ViewDistanceQuality
			&& MotionBlur == O.MotionBlur && bCinematicLook == O.bCinematicLook;
	}

	void FGraphicsSnapshot::Restore(UWorld* World, bool bSave) const
	{
		USailingSettings* S = USailingSettings::Get();
		S->Quality = ESailingQuality(Quality);
		S->ResolutionScale = ResolutionScale;
		S->AntiAliasing = AntiAliasing;
		S->ShadowQuality = ShadowQuality;
		S->LightingQuality = LightingQuality;
		S->ReflectionQuality = ReflectionQuality;
		S->CloudQuality = CloudQuality;
		S->WaterQuality = WaterQuality;
		S->FoliageQuality = FoliageQuality;
		S->ViewDistanceQuality = ViewDistanceQuality;
		S->MotionBlur = MotionBlur;
		S->bCinematicLook = bCinematicLook;
		if (bSave) S->Save();
		if (ASailingGameMode* GM = World ? World->GetAuthGameMode<ASailingGameMode>() : nullptr) GM->ApplyQualitySettings();
	}
}
