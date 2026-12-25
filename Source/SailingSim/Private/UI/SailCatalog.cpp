#include "UI/SailCatalog.h"
#include "UI/SailSplash.h"
#include "SailSession.h"
#include "SailSave.h"
#include "BoatModel.h"
#include "SailingSettings.h"
#include "PolarReference.h"
#include "SailingEnvironment.h"
#include "LakeData.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "WeatherDay.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

using namespace Sailing;

namespace SailCatalog
{
	FString FeetInches(double M)
	{
		const int32 TotalIn = FMath::RoundToInt(M / 0.0254);
		return FString::Printf(TEXT("%d′%d″"), TotalIn / 12, TotalIn % 12);
	}

	FString ClockText(float Hour)
	{
		const int32 Mins = FMath::RoundToInt(Hour * 60.f);
		return FString::Printf(TEXT("%02d:%02d"), (Mins / 60) % 24, Mins % 60);
	}

	FString MonthName(int32 Month)
	{
		static const TCHAR* N[] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"), TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
		return N[FMath::Clamp(Month, 1, 12) - 1];
	}

	namespace
	{
		void ReadWorld(FWorld& W)
		{
			FString Text;
			TSharedPtr<FJsonObject> Root;
			if (!FFileHelper::LoadFileToString(Text, *(FLakeData::DefaultDirectory() / (W.File + TEXT(".json"))))
				|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return;
			Root->TryGetBoolField(TEXT("ocean"), W.bOcean);   // docs/ocean-gale/: the same flag FLakeData reads
			if (const TSharedPtr<FJsonObject>* Grid = nullptr; Root->TryGetObjectField(TEXT("grid"), Grid))
			{
				const double Cell = (*Grid)->GetNumberField(TEXT("cell_m"));
				W.GridNorth = (*Grid)->GetNumberField(TEXT("origin_north_m"));
				W.GridEast = (*Grid)->GetNumberField(TEXT("origin_east_m"));
				W.GridHeightM = ((*Grid)->GetNumberField(TEXT("rows_north")) - 1) * Cell;
				W.GridWidthM = ((*Grid)->GetNumberField(TEXT("cols_east")) - 1) * Cell;
			}
			FString Projection;
			if (!Root->TryGetStringField(TEXT("projection"), Projection) || !Sailing::FGeoAnchor::ParseProj4(TCHAR_TO_UTF8(*Projection), W.Anchor))
			{
				W.Anchor = Sailing::FGeoAnchor::ForWorld(TCHAR_TO_UTF8(*W.File));
			}
			// The bake's docks, piers and breakwaters: the room a big boat has at each spot (LaunchSpotClearance).
			TArray<FLakeDock> Docks;
			const TArray<TSharedPtr<FJsonValue>>* DockValues = nullptr;
			if (Root->TryGetArrayField(TEXT("docks"), DockValues))
			{
				for (const TSharedPtr<FJsonValue>& V : *DockValues)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
					if (!O.IsValid() || !O->TryGetArrayField(TEXT("points"), Points)) continue;
					FLakeDock& D = Docks.AddDefaulted_GetRef();
					for (const TSharedPtr<FJsonValue>& P : *Points)
					{
						const TArray<TSharedPtr<FJsonValue>>& XY = P->AsArray();
						if (XY.Num() >= 2) D.Points.Add(FVector2D(XY[0]->AsNumber(), XY[1]->AsNumber()));
					}
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* Spots = nullptr;
			if (Root->TryGetArrayField(TEXT("launch_spots"), Spots))
			{
				for (const TSharedPtr<FJsonValue>& V : *Spots)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					FSpot S;
					S.Name = O->GetStringField(TEXT("name"));
					// A renamed spot keeps its save id with an "id" field in the bake.
					if (!O->TryGetStringField(TEXT("id"), S.Id) || S.Id.IsEmpty()) S.Id = SpotId(S.Name);
					const TArray<TSharedPtr<FJsonValue>>& XY = O->GetArrayField(TEXT("xy"));
					S.North = XY[0]->AsNumber();
					S.East = XY[1]->AsNumber();
					S.Heading = O->GetNumberField(TEXT("heading"));
					O->TryGetNumberField(TEXT("depth_m"), S.DepthM);
					S.ClearM = LaunchSpotClearance(Docks, S.North, S.East);
					const Sailing::FLatLon Geo = W.Anchor.ToLatLon({ S.North, S.East });
					S.Lat = FMath::RoundToDouble(Geo.LatDeg * 1e8) / 1e8;
					S.Lon = FMath::RoundToDouble(Geo.LonDeg * 1e8) / 1e8;
					W.Spots.Add(S);
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* Navaids = nullptr;
			if (Root->TryGetArrayField(TEXT("navaids"), Navaids)) W.Facts.Insert({ FString::FromInt(Navaids->Num()), TEXT("Buoys and lights") }, 0);
		}

		TArray<FWorld> MakeWorlds()
		{
			TArray<FWorld> Out;
			{
				FWorld W;
				W.Index = 0; W.File = TEXT("RayHubbard"); W.Name = TEXT("Lake Ray Hubbard"); W.Tagline = TEXT("Fresh water · No tide");
				W.Description = TEXT("Your home lake east of Dallas. Leave from Lakeside Yacht Club in Heath, short-tack under the I-30 "
					"causeway, and learn to read gusts coming off the trees. Pop-up afternoon storms in summer.");
				W.MapTexture = TEXT("/Game/UI/T_Map_RayHubbard.T_Map_RayHubbard");
				W.CardTexture = TEXT("/Game/UI/T_Card_RayHubbard.T_Card_RayHubbard");
				W.TitleTexture = TEXT("/Game/UI/T_Title_RayHubbard.T_Title_RayHubbard");
				// #490: what each still shows (Tools/ui/make_ui_art.py): a Catalina 30, the J/22, the storm (the J/22 small under the shelf
				// cloud: storm-lake.camera.json is a Chase shot of her), the Sunfish, the Catalina 22. The lake has no boat-free still,
				// so its other boats load on the plain screen.
				// 5..11: the slice boats in the other looks (docs/loading-stills, scenes.csv order).
				W.LoadingBoats = { int32(EBoatType::Catalina30), int32(EBoatType::J22), int32(EBoatType::J22), int32(EBoatType::Sunfish), int32(EBoatType::Catalina22),
					int32(EBoatType::J22), int32(EBoatType::Sunfish), int32(EBoatType::J22), int32(EBoatType::Sunfish), int32(EBoatType::Sunfish), int32(EBoatType::J22), int32(EBoatType::Sunfish) };
				// Their light (each capture's camera.json): rh-c30-evening 19:36 in June, sun 10.8 deg; j22-moderate-chase noon;
				// storm-lake the shelf cloud; the Sunfish and Catalina 22 chase stills a fair afternoon (docs/ui-490); then
				// j22/sunfish-lowsun (19:36 in June), j22/sunfish-grey (overcast), sunfish-storm, j22/sunfish-night (21:30, moon).
				W.LoadingLooks = { ELoadingLook::LowSun, ELoadingLook::Day, ELoadingLook::Storm, ELoadingLook::Day, ELoadingLook::Day,
					ELoadingLook::LowSun, ELoadingLook::LowSun, ELoadingLook::Grey, ELoadingLook::Grey, ELoadingLook::Storm, ELoadingLook::Night, ELoadingLook::Night };
				for (int32 I = 0; I < W.LoadingBoats.Num(); ++I) W.LoadingTextures.Add(FString::Printf(TEXT("/Game/UI/T_Load_RayHubbard_%d.T_Load_RayHubbard_%d"), I, I));
				ReadWorld(W);
				W.Facts.Add({ TEXT("22,745"), TEXT("Acres") });
				W.Facts.Add({ FString::FromInt(W.Spots.Num()), TEXT("Launch spots") });
				W.Facts.Add({ TEXT("6"), TEXT("Day Sailor lessons") });
				W.Facts.Add({ TEXT("435.5 ft"), TEXT("Pool level") });
				if (W.Spots.Num() > 0) { W.Spots[0].Tag = TEXT("Home"); W.Spots[0].StartType = TEXT("At the dock"); }
				Out.Add(W);
			}
			{
				FWorld W;
				W.Index = 1; W.File = TEXT("GalvestonBay"); W.Name = TEXT("Galveston Bay & Gulf"); W.Tagline = TEXT("Tide · Current · Ship traffic");
				W.Description = TEXT("Built from NOAA charts, with every buoy and light where it really is. Work the tide and current, cross the "
					"Houston Ship Channel with the ships, and take the 45-mile Gulf passage from Galveston to Freeport.");
				W.bTidal = true;
				W.MapTexture = TEXT("/Game/UI/T_Map_GalvestonBay.T_Map_GalvestonBay");
				W.CardTexture = TEXT("/Game/UI/T_Card_GalvestonBay.T_Card_GalvestonBay");
				W.TitleTexture = TEXT("/Game/UI/T_Title_GalvestonBay.T_Title_GalvestonBay");
				W.LoadingBoats = { int32(EBoatType::J22), int32(EBoatType::Hobie16), int32(EBoatType::Sunfish) };   // #490
				W.LoadingLooks = { ELoadingLook::Day, ELoadingLook::Day, ELoadingLook::Day };   // bay chase stills and sunfish-reach: 13:00, fair
				for (int32 I = 0; I < 3; ++I) W.LoadingTextures.Add(FString::Printf(TEXT("/Game/UI/T_Load_GalvestonBay_%d.T_Load_GalvestonBay_%d"), I, I));
				ReadWorld(W);
				W.Facts.Add({ FString::FromInt(W.Spots.Num()), TEXT("Launch spots") });
				W.Facts.Add({ TEXT("45 nm"), TEXT("Gulf passage") });
				W.Facts.Add({ TEXT("1°28′ E"), TEXT("Variation") });
				if (W.Spots.Num() > 1) W.Spots[1].Tag = TEXT("Busy");
				Out.Add(W);
			}
			{
				// world-marseille: the first port baked from a box and a name (Tools/coast/worlds/Marseille.json).
				FWorld W;
				W.Index = 3; W.File = TEXT("Marseille"); W.Name = TEXT("Marseille & Cassis"); W.Tagline = TEXT("Mediterranean · Mistral · Islands");   // "& the Calanques" ran off the card
				W.Description = TEXT("Leave the Vieux-Port under Notre-Dame de la Garde, round the Chateau d'If and the Frioul islands, and "
					"follow the limestone Calanques to Cassis. Clear blue water, swell from the open sea, and the mistral off the hills.");
				W.MapTexture = TEXT("/Game/UI/T_Map_Marseille.T_Map_Marseille");
				W.CardTexture = TEXT("/Game/UI/T_Card_Marseille.T_Card_Marseille");
				W.TitleTexture = TEXT("/Game/UI/T_Title_Marseille.T_Title_Marseille");
				W.LoadingBoats = { int32(EBoatType::J22), int32(EBoatType::J22), int32(EBoatType::J22) };   // #490: the J/22 in all three
				W.LoadingLooks = { ELoadingLook::Day, ELoadingLook::Day, ELoadingLook::Day };   // clear Mediterranean days
				for (int32 I = 0; I < 3; ++I) W.LoadingTextures.Add(FString::Printf(TEXT("/Game/UI/T_Load_Marseille_%d.T_Load_Marseille_%d"), I, I));
				ReadWorld(W);
				W.Facts.Add({ FString::FromInt(W.Spots.Num()), TEXT("Launch spots") });
				W.Facts.Add({ TEXT("2"), TEXT("Ports: Marseille, Cassis") });
				W.Facts.Add({ TEXT("2°50′ E"), TEXT("Variation") });
				if (W.Spots.Num() > 0) W.Spots[0].Tag = TEXT("Home");
				Out.Add(W);
			}
			{
				// World streaming (docs/world-streaming): Galveston Bay and the Gulf passage as one coast, streamed as you sail
				// (Tools/coast/compose_world.py). The bay's art for now: the map frame is the bay's.
				FWorld W;
				W.Index = 4; W.File = TEXT("TexasCoast"); W.Name = TEXT("The Texas coast"); W.Tagline = TEXT("Clear Lake to Freeport · One sail");
				W.Description = TEXT("Galveston Bay and the Gulf as one coast: leave Kemah, run down the ship channel, out through Bolivar Roads "
					"and the jetties, and on along the beaches to Freeport, 105 km with no loading screen on the way.");
				W.bTidal = true;
				W.MapTexture = TEXT("/Game/UI/T_Map_GalvestonBay.T_Map_GalvestonBay");
				W.CardTexture = TEXT("/Game/UI/T_Card_GalvestonBay.T_Card_GalvestonBay");
				W.TitleTexture = TEXT("/Game/UI/T_Title_GalvestonBay.T_Title_GalvestonBay");
				W.LoadingBoats = { int32(EBoatType::J22), int32(EBoatType::Hobie16), int32(EBoatType::Sunfish) };   // #490
				W.LoadingLooks = { ELoadingLook::Day, ELoadingLook::Day, ELoadingLook::Day };   // bay chase stills and sunfish-reach: 13:00, fair
				for (int32 I = 0; I < 3; ++I) W.LoadingTextures.Add(FString::Printf(TEXT("/Game/UI/T_Load_GalvestonBay_%d.T_Load_GalvestonBay_%d"), I, I));
				ReadWorld(W);
				W.Facts.Add({ FString::FromInt(W.Spots.Num()), TEXT("Launch spots") });
				W.Facts.Add({ TEXT("105 km"), TEXT("Clear Lake to Freeport") });
				W.Facts.Add({ TEXT("Open"), TEXT("No loading screens") });
				Out.Add(W);
			}
			{
				FWorld W;
				W.Index = 5; W.File = TEXT("MiamiBimini"); W.Name = TEXT("Miami to Bimini");
				W.Tagline = TEXT("Bimini · Nassau · The Exumas");
				W.Description = TEXT("Start off Fowey Rocks and follow the marks to the anchoring area west of Alice Town. "
					"Beyond Bimini, explore Nassau, Staniel Cay and George Town in free sail. Island depths are approximate.");
				W.bTidal = true;
				W.MapTexture = TEXT("/Game/UI/T_Map_MiamiBimini.T_Map_MiamiBimini");
				W.CardTexture = TEXT("/Game/UI/T_Card_MiamiBimini.T_Card_MiamiBimini");
				W.TitleTexture = W.CardTexture;
				ReadWorld(W);
				W.Facts.Add({ TEXT("43 nm"), TEXT("Marked crossing") });
				W.Facts.Add({ FString::FromInt(W.Spots.Num()), TEXT("Launch spots") });
				for (auto& S : W.Spots) S.Tag = TEXT("Coast");
				Out.Add(W);
			}
			for (FWorld& W : Out)
			{
				W.Id = FSailSave::WorldId(W.Index);
				for (FSpot& S : W.Spots)
				{
					if (S.StartType.IsEmpty()) S.StartType = TEXT("Under sail");
					if (S.Tag.IsEmpty()) S.Tag = W.Index == 0 ? TEXT("Lake") : (W.Index == 3 ? TEXT("Sea") : TEXT("Bay"));
					S.Detail = FString::Printf(TEXT("Heading %03.0f° · %s"), S.Heading, *S.StartType);
				}
			}
			return Out;
		}

		struct FWords { const TCHAR* TypeLine; const TCHAR* Description; int32 Handling; std::initializer_list<const TCHAR*> Flags; bool bDinghy; float Comfort, Reef; };

		const FWords& Words(int32 Type)
		{
			static const FWords W[] = {
				{ TEXT("Keelboat · 3 to 4 crew"), TEXT("The keelboat you learn on at the club. Stable, responsive tiller, fractional rig. Shows every trim mistake without punishing it."), 2, { TEXT("Spinnaker") }, false, 14.f, 18.f },
				{ TEXT("Dinghy · single-handed"), TEXT("The beach classic: a lateen rig on a surfboard of a hull. Wet, simple and quick to capsize, and quick to right again."), 3, { TEXT("Capsize"), TEXT("Lateen rig") }, true, 10.f, 15.f },
				{ TEXT("Olympic dinghy · single"), TEXT("The Olympic single-hander. Hike hard upwind, steer through every wave. Rewards fitness and fine trim."), 4, { TEXT("Capsize"), TEXT("Hiking") }, true, 10.f, 16.f },
				{ TEXT("Trailerable keelboat"), TEXT("The family weekender: a swing keel, a cabin and an outboard. Forgiving, roomy, a little sluggish."), 2, { TEXT("Outboard"), TEXT("Reef") }, false, 12.f, 16.f },
				{ TEXT("Coastal cruiser"), TEXT("A 30-foot cruiser with a wheel and an inboard diesel: the step up to coastal cruising and docking under power."), 3, { TEXT("Inboard"), TEXT("Wheel"), TEXT("Reef") }, false, 15.f, 20.f },
				{ TEXT("Beach catamaran"), TEXT("Twin hulls and a trapeze. Flies a hull in a breeze and goes very fast, until you bury a bow."), 4, { TEXT("Capsize"), TEXT("Trapeze") }, true, 12.f, 18.f },
				{ TEXT("Trailerable trimaran"), TEXT("Folding amas and a big rig: double-digit speeds on a reach, a light touch on the helm."), 4, { TEXT("Outboard"), TEXT("Spinnaker") }, false, 14.f, 20.f },
				{ TEXT("Cruising catamaran"), TEXT("Forty-five feet of steady platform with two engines. No heel, slow to tack, a lot of windage at the dock."), 3, { TEXT("Twin engines"), TEXT("Wheel") }, false, 16.f, 22.f },
				{ TEXT("Racing maxi · 12 crew"), TEXT("The prologue's 100-foot offshore racer: twin wheels, three grinders, a 6 m keel and black membrane sails. Fast and heavy, and every trim is a crew job."), 5, { TEXT("Wheel"), TEXT("Grinders"), TEXT("Inboard") }, false, 18.f, 25.f },
				{ TEXT("Racing yacht · 1937"), TEXT("Bluebonnet, our own 1930s racing yacht: 131 feet of varnish and cotton, a 157-foot mast, a wheel and thirty crew. No engine, and she needs deep water under her 15-foot keel."), 5, { TEXT("Wheel"), TEXT("Spinnaker"), TEXT("No engine") }, false, 16.f, 22.f },
				{ TEXT("Frigate · 1797"), TEXT("Commonwealth, our own heavy frigate: 215 feet overall, three masts of square sails, a deck of 24-pounders and 450 crew. You give the orders; she tacks in minutes, not seconds, and needs deep water under her 21-foot keel."), 5, { TEXT("Square rig"), TEXT("Wheel"), TEXT("No engine") }, false, 18.f, 26.f },
				{ TEXT("Foiling dinghy"), TEXT(""), 5, {}, true, 14.f, 18.f },   // the moth: not listed yet (MakeBoats skips her)
				{ TEXT("Bluewater cruiser"), TEXT("A protected centre cockpit, twin wheels and a lead bulb keel. Give her room to turn and watch the depth on the way into harbour."), 4, { TEXT("Inboard"), TEXT("Reef"), TEXT("A2") }, false, 16.f, 22.f },
			};
			static_assert(UE_ARRAY_COUNT(W) == int32(EBoatType::Count), "indexed by EBoatType");
			return W[FMath::Clamp(Type, 0, int32(UE_ARRAY_COUNT(W)) - 1)];
		}

		TArray<FBoat> MakeBoats()
		{
			TArray<FBoat> Out;
			for (int32 T = 0; T < int32(EBoatType::Count); ++T)
			{
				// The frigate (docs/frigate-physics/) is listed with the rest since her model, rig and orders panel came in
				// (docs/frigate-import/, #819).
				// The foiling moth (docs/moth-physics/) flies in the physics only until her model is imported (phase 2).
				if (T == int32(EBoatType::Moth)) continue;
				const FBoatConfig C = FBoatConfig::Make(EBoatType(T));
				const FWords& W = Words(T);
				FBoat B;
				B.Type = T;
				B.Name = UTF8_TO_TCHAR(BoatDisplayName(EBoatType(T)));
				B.TypeLine = W.TypeLine; B.Description = W.Description; B.Handling = W.Handling;
				for (const TCHAR* F : W.Flags) B.Flags.Add(F);
				B.bDinghy = W.bDinghy; B.bMultihull = C.bMultihull; B.ComfortKn = W.Comfort; B.ReefKn = W.Reef;
				B.Length = FeetInches(C.LengthOverall);
				B.Beam = FeetInches(C.Beam);
				B.Draft = FeetInches(C.Draft) + (C.HasBoard() ? TEXT(" board") : TEXT(""));
				const int32 Lb = FMath::RoundToInt((C.HullRigMass + C.BallastMass) / 0.45359237);
				B.Weight = FText::AsNumber(Lb).ToString() + TEXT(" lb");
				// Close-hauled at 12 kn: the reference polar's best upwind VMG point at the wind nearest 12 kn.
				const std::vector<FPolarPoint>& P = FleetReferencePolar(EBoatType(T));
				double BestTws = 1e9, BestVmg = 0.0, Speed = 0.0;
				for (const FPolarPoint& Pt : P) if (FMath::Abs(Pt.TrueWindKnots - 12.0) < FMath::Abs(BestTws - 12.0)) BestTws = Pt.TrueWindKnots;
				for (const FPolarPoint& Pt : P)
				{
					if (Pt.TrueWindKnots != BestTws || Pt.TrueWindAngleDeg > 70.0) continue;
					const double Vmg = Pt.BoatSpeedKnots * FMath::Cos(FMath::DegreesToRadians(Pt.TrueWindAngleDeg));
					if (Vmg > BestVmg) { BestVmg = Vmg; Speed = Pt.BoatSpeedKnots; }
				}
				B.CloseHauled = Speed > 0.0 ? FString::Printf(TEXT("%.1f kn"), Speed * 12.0 / BestTws) : FString(TEXT("–"));
				B.LengthM = float(C.LengthOverall); B.BeamM = float(C.Beam); B.WeightKg = float(C.HullRigMass + C.BallastMass);
				B.CloseHauledKn = float(Speed * 12.0 / BestTws);
				B.DraftM = float(C.Draft);
				Out.Add(B);
			}
			return Out;
		}
	}

	const TArray<FWorld>& Worlds() { static TArray<FWorld> W = MakeWorlds(); return W; }
	const FWorld& World(int32 Index)
	{
		// The Gulf passage is Galveston's card; the others by their own index.
		const int32 Want = Index == 2 ? 1 : Index;
		for (const FWorld& W : Worlds()) if (W.Index == Want) return W;
		return Worlds()[0];
	}
	TArray<FString> LoadingStills(const FWorld& W, int32 BoatType, ELoadingLook Look)
	{
		TArray<FString> Own, Neutral;
		for (int32 I = 0; I < W.LoadingTextures.Num(); ++I)
		{
			if (!W.LoadingBoats.IsValidIndex(I)) continue;   // untagged: could show any boat, so never shown
			if (!W.LoadingLooks.IsValidIndex(I) || W.LoadingLooks[I] != Look) continue;   // another weather's (or any): never
			const int32 Shows = W.LoadingBoats[I];
			if (Shows == BoatType) Own.Add(W.LoadingTextures[I]);
			else if (Shows == FWorld::NoBoat) Neutral.Add(W.LoadingTextures[I]);
		}
		return Own.Num() ? Own : Neutral;
	}
	ELoadingLook LoadingLook(const FSailConditions& K, int32 WorldIndex)
	{
		// The sky decides once the sun is up; after sunset every sky is a night still (a night storm is not the noon shelf).
		if (SunElevationDeg(K.LocalHour, K.Month, K.Day, WorldIndex) < -0.833) return ELoadingLook::Night;
		switch (K.Sky)
		{
		case ESailSky::Storms: return ELoadingLook::Storm;
		case ESailSky::Fog:        // runs as overcast (WeatherPresetFor): a grey still until fog has a look of its own
		case ESailSky::Overcast:
		case ESailSky::Rain:
		case ESailSky::LightRain:
		case ESailSky::SteadyRain:
		case ESailSky::Gale:   // docs/ocean-gale/: a grey sea under the gale's deck (no shelf cloud)
		case ESailSky::Hurricane: return ELoadingLook::Grey;   // docs/hurricane/: the same grey under the storm's deck
		default: break;
		}
		return SunElevationDeg(K.LocalHour, K.Month, K.Day, WorldIndex) < 12.0 ? ELoadingLook::LowSun : ELoadingLook::Day;
	}
	const TCHAR* LoadingLookName(ELoadingLook Look)
	{
		static const TCHAR* Names[] = { TEXT("Day"), TEXT("LowSun"), TEXT("Grey"), TEXT("Storm"), TEXT("Night") };
		return Names[FMath::Clamp(int32(Look), 0, int32(UE_ARRAY_COUNT(Names)) - 1)];
	}
	const FMiniMap& MiniMap(int32 SettingsWorld)
	{
		static TArray<FMiniMap> Maps = []()
		{
			TArray<FMiniMap> Out;
			// The Texas coast (4) draws the bay's minimap: its map frame is the bay's (the Gulf beyond it is off the map).
			const TCHAR* Files[] = { TEXT("RayHubbard"), TEXT("GalvestonBay"), TEXT("GulfPassage"), TEXT("Marseille"), TEXT("GalvestonBay"), TEXT("MiamiBimini") };
			for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Files)); ++I)
			{
				FWorld W;
				W.File = Files[I];
				ReadWorld(W);
				FMiniMap M;
				M.Texture = FString::Printf(TEXT("/Game/UI/T_MiniMap_%s.T_MiniMap_%s"), Files[I], Files[I]);
				M.GridNorth = W.GridNorth; M.GridEast = W.GridEast; M.GridHeightM = W.GridHeightM; M.GridWidthM = W.GridWidthM;
				M.SpanM = (I == 2 || I == 5) ? 8000.0 : 3000.0;   // offshore, the coast is further away
				Out.Add(M);
			}
			return Out;
		}();
		return Maps[FMath::Clamp(SettingsWorld, 0, Maps.Num() - 1)];
	}

	FString SpotId(const FString& Name)
	{
		FString Id;
		for (const TCHAR C : Name)
		{
			if (FChar::IsAlnum(C)) Id.AppendChar(FChar::ToLower(C));
			else if (!Id.IsEmpty() && !Id.EndsWith(TEXT("-"))) Id.AppendChar(TEXT('-'));
		}
		while (Id.EndsWith(TEXT("-"))) Id.LeftChopInline(1);
		return Id;
	}

	namespace
	{
		/** The three settings worlds' headers (0 lake, 1 Galveston Bay, 2 the Gulf passage), read once. */
		const TArray<FWorld>& SettingsWorlds()
		{
			static TArray<FWorld> Out = []()
			{
				TArray<FWorld> List;
				const TCHAR* Files[] = { TEXT("RayHubbard"), TEXT("GalvestonBay"), TEXT("GulfPassage"), TEXT("Marseille"), TEXT("TexasCoast"), TEXT("MiamiBimini") };
				for (const TCHAR* F : Files)
				{
					FWorld& W = List.AddDefaulted_GetRef();
					W.File = F;
					ReadWorld(W);
				}
				return List;
			}();
			return Out;
		}
	}

	const TArray<FSpot>& Spots(int32 SettingsWorld) { return SettingsWorlds()[FMath::Clamp(SettingsWorld, 0, SettingsWorlds().Num() - 1)].Spots; }
	const Sailing::FGeoAnchor& Anchor(int32 SettingsWorld) { return SettingsWorlds()[FMath::Clamp(SettingsWorld, 0, SettingsWorlds().Num() - 1)].Anchor; }

	const TArray<FString>& SpotIds(int32 SettingsWorld)
	{
		static TArray<TArray<FString>> Ids = []()
		{
			TArray<TArray<FString>> Out;
			for (int32 W = 0; W < SettingsWorlds().Num(); ++W)
			{
				TArray<FString>& List = Out.AddDefaulted_GetRef();
				for (const FSpot& S : Spots(W)) List.Add(S.Id);
			}
			return Out;
		}();
		return Ids[FMath::Clamp(SettingsWorld, 0, Ids.Num() - 1)];
	}

	const TArray<FBoat>& Boats() { static TArray<FBoat> B = MakeBoats(); return B; }
	const FBoat& Boat(int32 Type)
	{
		for (const FBoat& B : Boats()) if (B.Type == Type) return B;
		return Boats()[0]; // a boat the Boat screen does not list (the maxi) reads as the J/22's card
	}

	double SunElevationDeg(float Hour, int32 Month, int32 Day, int32 WorldIndex)
	{
		const bool bMarseille = WorldIndex == 3;
		const bool bMiami = WorldIndex == 5;
		const double Lat = bMiami ? 25.73 : WorldIndex == 0 ? 32.82 : (bMarseille ? 43.29 : 29.5);
		const double Lon = bMiami ? -80.23 : WorldIndex == 0 ? -96.5 : (bMarseille ? 5.37 : -94.9);
		const int32 Doy = FDateTime(2026, FMath::Clamp(Month, 1, 12), FMath::Clamp(Day, 1, 28)).GetDayOfYear();
		const bool bSummer = Month >= 3 && Month <= 10;
		const double Utc = bMiami ? (bSummer ? -4.0 : -5.0) : bMarseille ? (bSummer ? 2.0 : 1.0) : (bSummer ? -5.0 : -6.0);   // CEST / CET, CDT / CST
		double El = 0.0, Az = 0.0;
		ASailingEnvironment::SunPosition(Hour, Doy, Lat, Lon, Utc, El, Az);
		return El;
	}

	float SunsetHour(int32 Month, int32 Day, int32 WorldIndex)
	{
		for (double H = 15.0; H < 22.0; H += 1.0 / 60.0)
		{
			if (SunElevationDeg(float(H), Month, Day, WorldIndex) < -0.833) return float(H);
		}
		return 20.f;
	}

	FString Expect(float WindKn, float GustKn, int32 Sky, float Hour, int32 Month, int32 Day, int32 BoatType, int32 WorldIndex, bool bRealDay)
	{
		const FBoat& B = Boat(BoatType);
		FString S = FString::Printf(TEXT("%.0f kn, gusting %.0f. "), WindKn, GustKn);
		if (WindKn < 4.f) S += TEXT("Very light: expect to drift between puffs. ");
		else if (GustKn <= B.ComfortKn + 2.f) S += FString::Printf(TEXT("Good learning breeze for the %s. "), *B.Name);
		else if (GustKn <= B.ReefKn) S += FString::Printf(TEXT("Fresh. %s "), B.bDinghy ? *FString::Printf(TEXT("Hike hard and ease in the gusts on the %s."), *B.Name)
			: *FString::Printf(TEXT("Consider a reef on the %s."), *B.Name));
		else S += FString::Printf(TEXT("Strong. Realistic mode will %s the %s without a reef. "), B.bDinghy ? TEXT("capsize") : TEXT("overpower"), *B.Name);
		// Nov 11 2026 review: the storms preset's gust front reaches the start about 2.5 minutes in and has passed by about 10
		// (FWeatherSystem::kFrontArrives, kClear); a real day's storm comes when it reached the lake that day.
		if (Sky == 3) S += bRealDay ? TEXT("A thunderstorm comes through when it did that day, with a gust front of 35 kn or more. ")
			: TEXT("A thunderstorm arrives within minutes: its gust front brings 40 kn or more, then it clears in about ten minutes. ");
		if (Sky == 5) S += TEXT("Heavy rain all day: the deck is wet and slippery, and visibility is down to about 2 miles. ");
		// docs/rain-hits/: the two gentler rains.
		if (Sky == int32(ESailSky::LightRain)) S += TEXT("Light rain: each drop leaves a ring on the water, and you can still see the far shore. The deck is wet. ");
		if (Sky == int32(ESailSky::SteadyRain)) S += TEXT("Steady rain: the water turns grey and speckled, the deck is wet and slippery, and the far shore is hazy. ");
		if (Sky == 4) S += WorldIndex == 1 ? TEXT("Visibility under half a mile; sound signals and radar matter. ") : TEXT("Low cloud and poor visibility. ");
		// docs/ocean-gale/: the Ocean gale card (ESailSky::Gale, the mistral's gale with its squall line, held). Plain words:
		// what it will do to a small boat, and what to do about it before leaving.
		if (Sky == int32(ESailSky::Gale))
			S += TEXT("A gale at sea: waves of 3 to 4 m (10 to 13 ft), flying spray, rain, and a squall line about four minutes in. ")
				TEXT("Small boats can capsize and keelboats can be knocked flat: reef (make the sail smaller) before you go out. ");
		// docs/waterspouts/: the Waterspout day card. The lesson is the real one: watch the cloud line, and get out of a
		// spout's way by sailing at right angles to its track, never toward it.
		if (Sky == int32(ESailSky::Waterspouts))
			S += TEXT("Warm and showery: waterspouts form under the cloud line offshore and drift with it. Close up a spout's wind ")
				TEXT("can knock a boat flat. Watch where each one is heading and sail at right angles to its track to stay clear. ");
		// docs/hurricane/: the Hurricane card (FHurricane's outer bands). Plain words: what it is, what it will do, what to do.
		if (Sky == int32(ESailSky::Hurricane))
			S += TEXT("A hurricane is about 120 km (75 miles) away and slowly coming closer. You are in its outer rain bands: ")
				TEXT("the first rain band reaches you within minutes, then one about every 45 minutes, ten minutes of blinding rain and stronger wind each, and the seas are 5 to 6 m (16 to 20 ft). ")
				TEXT("No sailor goes out in this on purpose: reef right down (make the sail as small as it goes) and expect to be knocked flat. ");
		S += FString::Printf(TEXT("Sunset %s."), *ClockText(SunsetHour(Month, Day, WorldIndex)));
		return S;
	}
}

const TArray<SailCatalog::FRealDay>& SailCatalog::RealDays()
{
	// Plain data read once (no UObjects): every baked day, oldest first, with a summary from its own timeline.
	static TArray<FRealDay> Days = []
	{
		TArray<FRealDay> Out;
		const FString Dir = FPaths::ProjectContentDir() / TEXT("TerrainData") / TEXT("Weather");
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.wxday")), true, false);
		Files.Sort();
		for (const FString& F : Files)
		{
			TArray<uint8> Bytes;
			Sailing::FWeatherDay Day;
			if (!FFileHelper::LoadFileToArray(Bytes, *(Dir / F), FILEREAD_Silent) || !Day.LoadFromMemory(Bytes.GetData(), size_t(Bytes.Num()))) continue;
			FRealDay R;
			R.Date = UTF8_TO_TCHAR(Day.Date.c_str());
			R.Title = UTF8_TO_TCHAR(Day.Title.c_str());
			R.StartHour = float(Day.StartHour);
			R.Month = Day.Month();
			R.Day = Day.DayOfMonth();
			R.bStorm = Day.bStorm;
			const Sailing::FWeatherHour H = Day.At(Day.StartHour);
			R.Summary = FString::Printf(TEXT("%s · %.0f kn %s · %s"), *R.Date, H.WindKnots,
				*USailSessionSubsystem::CompassPoint(float(H.FromDegrees)), *ClockText(R.StartHour));
			Out.Add(R);
		}
		return Out;
	}();
	return Days;
}

namespace SailCatalog
{
	FString UnrealNotice()
	{
		return FString::Printf(TEXT("Ready About: Sailing uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. Unreal® Engine, Copyright 1998 – %d, Epic Games, Inc. All rights reserved."),
			FDateTime::UtcNow().GetYear());
	}

	FString CreditsPath()
	{
		return FPaths::ProjectDir() / TEXT("CREDITS.md");
	}

	namespace
	{
		/** Inline Markdown to plain text: code spans and bold lose their marks, a link keeps its words and, unless it is a
		 *  Commons file page (the title names the file), its address in brackets. */
		FString PlainCredit(const FString& In)
		{
			FString S = In.Replace(TEXT("`"), TEXT("")).Replace(TEXT("**"), TEXT(""));
			FString Out;
			int32 I = 0;
			while (I < S.Len())
			{
				if (S[I] == TEXT('['))
				{
					// The label may hold brackets itself ("Laser 2000 [...]"): match the ] that is followed by (.
					int32 Depth = 0, Close = INDEX_NONE;
					for (int32 J = I; J < S.Len(); ++J)
					{
						if (S[J] == TEXT('[')) ++Depth;
						else if (S[J] == TEXT(']') && --Depth == 0) { Close = J; break; }
					}
					if (Close != INDEX_NONE && Close + 1 < S.Len() && S[Close + 1] == TEXT('('))
					{
						// The address runs to the ) that closes it (addresses can hold balanced brackets).
						int32 Paren = 0, UrlEnd = INDEX_NONE;
						for (int32 J = Close + 1; J < S.Len(); ++J)
						{
							if (S[J] == TEXT('(')) ++Paren;
							else if (S[J] == TEXT(')') && --Paren == 0) { UrlEnd = J; break; }
						}
						if (UrlEnd != INDEX_NONE)
						{
							const FString Label = S.Mid(I + 1, Close - I - 1), Url = S.Mid(Close + 2, UrlEnd - Close - 2);
							Out += Label;
							// Web addresses stay (attribution); a link to a file in the repo (the GSHHG notices' docs/ copies) keeps its
							// label only: the files ship beside the game (SailingSim.Build.cs), not at that path.
							const bool bWeb = Url.Contains(TEXT("://")) || Url.StartsWith(TEXT("doi:")) || Url.StartsWith(TEXT("www."));
							if (bWeb && !Url.Contains(TEXT("commons.wikimedia.org/wiki/File"))) Out += TEXT(" (") + Url + TEXT(")");
							I = UrlEnd + 1;
							continue;
						}
					}
				}
				Out.AppendChar(S[I++]);
			}
			return Out;
		}
	}

	TArray<FCreditLine> ParseCredits(const FString& Markdown)
	{
		TArray<FCreditLine> Out;
		Out.Add({ ECreditKind::Notice, UnrealNotice() });
		TArray<FString> Lines;
		Markdown.ParseIntoArrayLines(Lines, false);
		bool bOpen = false;   // the last line is a paragraph or bullet that the next indented or plain line continues
		bool bSkip = false;   // inside <!-- game:skip --> ... <!-- game:end -->: the repo's own notes, not for players
		for (const FString& Raw : Lines)
		{
			const FString Line = Raw.TrimEnd();
			const FString Trimmed = Line.TrimStart();
			if (Trimmed.StartsWith(TEXT("<!--")))
			{
				const FString Marker = Trimmed.Mid(4).TrimStart();   // any spacing after <!--
				if (Marker.StartsWith(TEXT("game:skip"))) bSkip = true;
				else if (Marker.StartsWith(TEXT("game:end"))) bSkip = false;
				bOpen = false;
				continue;   // comments are never shown
			}
			if (bSkip) continue;
			if (Trimmed.IsEmpty()) { bOpen = false; continue; }
			if (Trimmed.StartsWith(TEXT("#")))
			{
				int32 Level = 0;
				while (Level < Trimmed.Len() && Trimmed[Level] == TEXT('#')) ++Level;
				const ECreditKind Kind = Level <= 1 ? ECreditKind::Heading1 : (Level == 2 ? ECreditKind::Heading2 : ECreditKind::Heading3);
				Out.Add({ Kind, PlainCredit(Trimmed.Mid(Level).TrimStartAndEnd()) });
				bOpen = false;
			}
			else if (Trimmed.StartsWith(TEXT("- ")) || Trimmed.StartsWith(TEXT("* ")))
			{
				Out.Add({ ECreditKind::Bullet, Trimmed.Mid(2).TrimStart() });
				bOpen = true;
			}
			else if (bOpen)
			{
				Out.Last().Text += TEXT(" ") + Trimmed;
			}
			else
			{
				Out.Add({ ECreditKind::Paragraph, Trimmed });
				bOpen = true;
			}
		}
		// Inline marks after joining, so a link broken over two lines still reads as one.
		for (FCreditLine& L : Out) if (L.Kind == ECreditKind::Paragraph || L.Kind == ECreditKind::Bullet) L.Text = PlainCredit(L.Text);
		return Out;
	}

	FString BuildStamp()
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("BuildStamp/version.txt")))) return FString();
		Text.TrimStartAndEndInline();
		return Text;
	}

	TArray<FCreditLine> Credits()
	{
		FString Text;
		if (FFileHelper::LoadFileToString(Text, *CreditsPath()))
		{
			TArray<FCreditLine> Parsed = ParseCredits(Text);
			// NVIDIA's RTX SDKs licence (supplement 7.1b): attribute DLSS in the credits of a game that ships it.
			if (SailSplash::NvidiaPluginPresent()) Parsed.Insert({ ECreditKind::Notice, SailSplash::NvidiaAttribution() + TEXT(".") }, 1);
			return Parsed;
		}
		TArray<FCreditLine> Out;
		Out.Add({ ECreditKind::Notice, UnrealNotice() });
		Out.Add({ ECreditKind::Paragraph, TEXT("CREDITS.md is missing from this build.") });
		return Out;
	}

	bool IsOceanWorld(int32 Index)
	{
		// World() maps the Gulf passage (2) to Galveston's card; an unknown index falls back to the lake (not ocean).
		for (const FWorld& W : Worlds()) if (W.Index == (Index == 2 ? 1 : Index)) return W.bOcean;
		return false;
	}

	bool InSliceWorld(int32 Index)
	{
		// Ray Hubbard (the slice) and Galveston Bay (the stretch, #407: decided at the Nov 14 build).
		return !USailingSettings::SliceOnly() || Index == 0 || Index == 1;
	}

	bool InSliceBoat(int32 Type)
	{
		using Sailing::EBoatType;
		// (Bluebonnet, the J-Class, joined the slice on Bean's word, Nov 17 2026: docs/jclass-14/; the frigate Commonwealth
		// on his word the same day, listed since #819 drew her.)
		return !USailingSettings::SliceOnly() || Type == int32(EBoatType::J22) || Type == int32(EBoatType::Sunfish) || Type == int32(EBoatType::Catalina22)
			|| Type == int32(EBoatType::Bluebonnet) || Type == int32(EBoatType::Commonwealth);
	}

	bool IsWithdrawnBoat(int32 /*Type*/)
	{
		return false;
	}

	bool InSliceTier(const FString& TierId)
	{
		return !USailingSettings::SliceOnly() || TierId == TEXT("day-sailor") || TierId == TEXT("club-racer") || TierId == TEXT("coastal-cruiser");
	}

	FString DepthLockReason(int32 WorldIndex, int32 Spot, int32 BoatType)
	{
		const FWorld& W = World(WorldIndex);
		const TArray<FBoat>& Fleet = Boats();
		const FBoat* B = Fleet.FindByPredicate([BoatType](const FBoat& It) { return It.Type == BoatType; });   // (by type: the moth is not listed)
		if (!W.Spots.IsValidIndex(Spot) || !B) return FString();
		const double Draft = B->DraftM, Length = B->LengthM;
		const FSpot& Here = W.Spots[Spot];
		if (LaunchSpotFits(Here.DepthM, Draft, Here.ClearM, Length)) return FString();
		// (The deepest spot she fits: the start the game falls back to, ASailingGameMode::GetLaunchSpot.)
		const FSpot* Deepest = nullptr;
		for (const FSpot& S : W.Spots) if (LaunchSpotFits(S.DepthM, Draft, S.ClearM, Length) && (!Deepest || S.DepthM > Deepest->DepthM)) Deepest = &S;
		// Bean Dec 5 2026: say why, with the numbers, never just "locked". (LaunchSpotFits: a fifth of her draft under the
		// keel, and a ship two lengths of open water to the nearest dock.)
		const FString Need = LaunchSpotFits(Here.DepthM, Draft)
			? FString::Printf(TEXT("No room to start her at %s: she is %.0f m long and needs %.0f m of open water to the nearest dock; it has %.0f m."),
				*Here.Name, Length, 2.0 * Length, Here.ClearM)
			: FString::Printf(TEXT("The water at %s is too shallow for her: %.1f m deep, and her keel needs %.1f m (she draws %.1f m)."),
				*Here.Name, Here.DepthM, 1.2 * Draft, Draft);
		return Deepest ? FString::Printf(TEXT("%s To sail her, go back and start from %s."), *Need, *Deepest->Name)
			: FString::Printf(TEXT("%s No launch spot in this world can take her."), *Need);
	}

	FString DepthLockLabel(int32 WorldIndex, int32 Spot, int32 BoatType)
	{
		const FWorld& W = World(WorldIndex);
		const TArray<FBoat>& Fleet = Boats();
		const FBoat* Found = Fleet.FindByPredicate([BoatType](const FBoat& It) { return It.Type == BoatType; });
		if (!W.Spots.IsValidIndex(Spot) || !Found) return FString();
		const FSpot& Here = W.Spots[Spot];
		const FBoat& B = *Found;
		if (LaunchSpotFits(Here.DepthM, B.DraftM, Here.ClearM, B.LengthM)) return FString();
		return LaunchSpotFits(Here.DepthM, B.DraftM) ? FString(TEXT("No room here")) : FString(TEXT("Too shallow here"));
	}
}
