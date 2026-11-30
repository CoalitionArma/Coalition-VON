class CVON_StationaryRadioComponentClass: CVON_RadioComponentClass
{
}

//Nobody carries a set placed in the world, so it stands in as its own carrier and never counts as dropped
//==========================================================================================================================================================================
class CVON_StationaryRadioComponent: CVON_RadioComponent
{
	[Attribute("", desc: "Faction key the set starts with (e.g. BLUFOR). Empty: the first player of a military faction to grab the handset keys it with their own.")]
	string m_sFactionKeyOverride;

	[Attribute("", desc: "Frequency the set starts on whenever it is keyed. Empty: the faction's long-range frequency when there is no frequency config, else the config's first long-range frequency, else channel 1.")]
	string m_sStartFrequency;

	[Attribute("0", desc: "The speaker starts on")]
	bool m_bSpeakerOnByDefault;

	[Attribute("2", desc: "Metres from the set to pick up its handset")]
	float m_fHandsetReach;

	[Attribute("4", desc: "Metres from the set before the cord pulls the handset out of your hand")]
	float m_fHandsetCordLength;

	[Attribute("0", desc: "Can be re-keyed: a player of another military faction holding the handset can fill the set with their key")]
	bool m_bAllowRekey;

	static const int STATION_RADIO_RANGE = 20000;	// metres, used when the prefab leaves m_iRadioRange unset
	static const float SPEAKER_SWITCH_REACH = 2.5;	// metres from the set to reach its speaker switch

	int m_iHolderPlayerId;	// server: the gamemode's key for removing this set's holder without a search
	protected bool m_bKeyFilling;

	//Lets paths shared with other radios skip station bookkeeping where there is no station
	protected static ref array<CVON_StationaryRadioComponent> s_aStations = {};

	static bool Exists()
	{
		return !s_aStations.IsEmpty();
	}

	//A user action's owner can already be gone when it is queried
	static CVON_StationaryRadioComponent FindStation(IEntity owner)
	{
		if (!owner)
			return null;
		return CVON_StationaryRadioComponent.Cast(owner.FindComponent(CVON_StationaryRadioComponent));
	}

	void ~CVON_StationaryRadioComponent()
	{
		s_aStations.RemoveItem(this);
		CVON_VONGameModeComponent gamemode = CVON_VONGameModeComponent.GetInstance();
		if (gamemode)
			gamemode.ForgetStation(this);
	}

	//The set is the radio's carrier
	//==========================================================================================================================================================================
	override IEntity GetCarrier()
	{
		return GetOwner();
	}

	//Never lying loose on the ground, so the speaker switch decides whether it plays
	override bool IsDropped()
	{
		return false;
	}

	//An unkeyed set stays silent: its speaker switch may flip, but it plays only once it has a key
	override bool HasActiveSpeaker()
	{
		return m_sFactionKey != "" && super.HasActiveSpeaker();
	}

	override int GetSpeakerRange()
	{
		return m_iSpeakerRange;
	}

	override bool CanUseSpeaker()
	{
		return true;
	}

	override bool SpeakerOnByDefault()
	{
		return m_bSpeakerOnByDefault;
	}

	//m_iRadioRange belongs to CVON_RadioComponent, whose default suits a handheld; a station reaches further
	//==========================================================================================================================================================================
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		s_aStations.Insert(this);
		//Frames until the set is keyed (the gamemode may not exist yet at post init)
		SetEventMask(owner, EntityEvent.FRAME);

		BaseContainer source = GetComponentSource(owner);
		if (source && !source.IsVariableSet("m_iRadioRange"))
			m_iRadioRange = STATION_RADIO_RANGE;
	}

	//Only the mission's key here; a set without one waits for its first user (GrabHandsetServer). Nothing
	//without CVON's gamemode.
	//==========================================================================================================================================================================
	override void InitializeRadios()
	{
		//Without the gamemode there is nothing to wait for (picking up the handset sets the frame again)
		if (!CVON_VONGameModeComponent.GetInstance())
		{
			ClearEventMask(GetOwner(), EntityEvent.FRAME);
			return;
		}

		if (m_sFactionKey != "")
			return;

		if (m_sFactionKeyOverride == "")
		{
			//Unkeyed with no override: nothing to poll for until a handset is held (GrabHandsetServer sets the frame again)
			if (m_HandMicHolder == RplId.Invalid())
				ClearEventMask(GetOwner(), EntityEvent.FRAME);
			return;
		}

		InitializeForFaction(m_sFactionKeyOverride);
	}

	//Rebuilt channels move every index, so the start frequency is picked again
	//==========================================================================================================================================================================
	override protected void OnChannelsInitialized()
	{
		SelectStartingChannel();
	}

	//Copied channels bypass faction initialization, so the set picks its own net and registers its speaker here
	//==========================================================================================================================================================================
	override protected void SelectStartingChannel()
	{
		string startFrequency = m_sStartFrequency;
		CVON_VONGameModeComponent gamemode = CVON_VONGameModeComponent.GetInstance();
		FactionManager factionManager = GetGame().GetFactionManager();
		if (startFrequency == "" && (!gamemode || !gamemode.m_FreqConfig) && factionManager)
		{
			SCR_Faction faction = SCR_Faction.Cast(factionManager.GetFactionByKey(m_sOriginalFactionKey));
			if (faction && faction.GetFactionRadioFrequency() > 0)
				startFrequency = faction.GetFactionRadioFrequency().ToString();
		}

		//A long-range set: a command net, not the squad net that heads the list
		if (startFrequency == "")
		{
			array<string> longRange = {};
			GetConfiguredLongRangeFrequencies(m_sOriginalFactionKey, longRange);
			if (!longRange.IsEmpty())
				startFrequency = longRange[0];
		}

		int index = -1;
		if (startFrequency != "")
		{
			index = m_aChannels.Find(startFrequency);
			if (index < 0)
				index = m_aChannels.Insert(startFrequency);
		}

		if (index < 0)
			index = 0;

		m_iCurrentChannel = index + 1;
		m_sFrequency = m_aChannels.Get(index);

		if (!gamemode)
			return;

		gamemode.RegisterSpeakerRadio(this);
	}

	//Civilians and spectators must not be able to take a side's set
	//==========================================================================================================================================================================
	protected string GetMilitaryFactionKey(IEntity user)
	{
		if (!user)
			return "";

		FactionAffiliationComponent factionComp = FactionAffiliationComponent.Cast(user.FindComponent(FactionAffiliationComponent));
		if (!factionComp)
			return "";

		SCR_Faction faction = SCR_Faction.Cast(factionComp.GetAffiliatedFaction());
		if (!faction || !faction.IsMilitary())
			return "";
		return factionComp.GetAffiliatedFactionKey();
	}

	//Without the copied radio's time deviation the new side's radios wouldn't hear the set
	//==========================================================================================================================================================================
	override void KeyFillFromCrew(IEntity character)
	{
		super.KeyFillFromCrew(character);
		if (!m_bKeyFilling)
			return;
		m_bKeyFilling = false;
		BumpAndNotify();
	}

	override protected CVON_RadioComponent FindCrewRadio(IEntity character)
	{
		CVON_RadioComponent source = super.FindCrewRadio(character);
		m_bKeyFilling = true;
		m_iTimeDeviation = 0;
		if (source && !source.m_aChannels.IsEmpty())
			m_iTimeDeviation = source.m_iTimeDeviation;
		return source;
	}

	//Held back during a key fill so clients get one update, with the time deviation already set
	override protected void BumpAndNotify()
	{
		if (!m_bKeyFilling)
			super.BumpAndNotify();
	}

	//The first key sticks, so walking up to a set can't take it from its side
	//==========================================================================================================================================================================
	void KeyFillFromFirstUser(IEntity user)
	{
		if (m_sFactionKey == "" && GetMilitaryFactionKey(user) != "")
			KeyFillFromCrew(user);
	}

	//Shared by the action's visibility and the server's recheck, so the two can't drift
	//==========================================================================================================================================================================
	bool CanRekey(IEntity user)
	{
		if (!m_bAllowRekey || !CanOperate(user))
			return false;

		string factionKey = GetMilitaryFactionKey(user);
		return factionKey != "" && !SharesKey(factionKey);
	}

	//A switched-on speaker that stays silent reads as broken, so the player is told why
	//==========================================================================================================================================================================
	bool ShowNoKeyHint()
	{
		if (m_sFactionKey != "")
			return false;

		SCR_HintManagerComponent.ShowCustomHint("This set has no key yet. Pick up the handset to key it.", "Coalition VON", 4);
		return true;
	}

	//Authority (validated by the player controller)
	//==========================================================================================================================================================================
	override void GrabHandsetServer(IEntity holder)
	{
		KeyFillFromFirstUser(holder);
		super.GrabHandsetServer(holder);
	}

	//Authority (validated by the player controller): switched on with its speaker on, it joins calls already
	//under way too
	//==========================================================================================================================================================================
	override void TogglePowerServer()
	{
		super.TogglePowerServer();

		CVON_VONGameModeComponent gamemode = CVON_VONGameModeComponent.GetInstance();
		if (gamemode)
			gamemode.RefreshStationSpeaker(this);
	}

	//A living player within reach metres of the set
	//==========================================================================================================================================================================
	bool IsWithinReach(IEntity user, float reach)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(user);
		if (!character)
			return false;

		CharacterControllerComponent controller = character.GetCharacterController();
		if (!controller || controller.GetLifeState() != ECharacterLifeState.ALIVE)
			return false;

		return vector.Distance(user.GetOrigin(), GetOwner().GetOrigin()) <= reach;
	}

	//Holding the handset, alive, within the cord: may talk on the set and switch or tune it
	//==========================================================================================================================================================================
	bool CanOperate(IEntity user)
	{
		return IsHandsetHeldBy(user) && IsWithinReach(user, m_fHandsetCordLength);
	}

	//Authority: the cord only reaches so far from the set; the handset is also dropped if the holder is dead or
	//unconscious, or is no longer a connected player
	//==========================================================================================================================================================================
	override protected void CheckHandset(float timeSlice)
	{
		m_fHandsetCheckTimer -= timeSlice;
		if (m_fHandsetCheckTimer > 0)
			return;
		m_fHandsetCheckTimer = HANDSET_CHECK_INTERVAL;

		IEntity holder = GetHandsetHolder();
		if (!holder || GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(holder) <= 0)
		{
			ReleaseHandsetServer();
			return;
		}

		ChimeraCharacter holderCharacter = ChimeraCharacter.Cast(holder);
		if (holderCharacter)
		{
			SCR_CharacterControllerComponent holderController = SCR_CharacterControllerComponent.Cast(holderCharacter.GetCharacterController());
			if (holderController && holderController.GetLifeState() != ECharacterLifeState.ALIVE)
			{
				ReleaseHandsetServer();
				return;
			}
		}

		if (vector.Distance(holder.GetOrigin(), GetOwner().GetOrigin()) > m_fHandsetCordLength)
			ReleaseHandsetServer();
	}
}
