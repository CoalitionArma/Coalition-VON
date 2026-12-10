class CVON_TelephoneComponentClass: ScriptComponentClass
{
}

//A field telephone: everyone holding a receiver on the same circuit (CVON_TelephoneNetworkComponent)
//hears everyone else. The prefab needs an RplComponent and the CVON_Telephone* actions (see
//FieldTelephone_01.et).
//==========================================================================================================================================================================
class CVON_TelephoneComponent: ScriptComponent
{
	[Attribute("0", desc: "Pre-wired network: telephones with the same number above 0 are connected without a phone line. 0: this telephone needs a line laid to it. Game Masters change it in the telephone's attributes.", params: "0 9 1"), RplProp()]
	int m_iPrewiredNetwork;

	[Attribute("", UIWidgets.ResourceNamePicker, desc: "The receiver, shown on the cradle while nobody holds it", params: "et")]
	ResourceName m_sHandsetPrefab;

	[Attribute("0 0 0", desc: "Where the receiver sits, from the telephone's origin")]
	vector m_vHandsetOffset;

	[Attribute("0 0 0", desc: "The receiver's angles on the cradle (yaw, pitch, roll)")]
	vector m_vHandsetAngles;

	[Attribute("LeftHandProp", desc: "Bone of the holder's character the receiver goes in while they hold it")]
	string m_sHeldBone;

	[Attribute("0 0 0", desc: "Receiver's position in the holder's hand, from that bone")]
	vector m_vHeldOffset;

	[Attribute("0 0 0", desc: "Receiver's angles in the holder's hand")]
	vector m_vHeldAngles;

	[Attribute("0 0 0", desc: "Where phone lines attach, from the telephone's origin")]
	vector m_vLinePoint;

	//Who holds the receiver (player id), 0 when it's on the cradle
	[RplProp(onRplName: "OnHolderChanged")]
	int m_iHolderId;

	//Server: joined to its pre-wired network by a generated phone line, rather than without one
	bool m_bPrewiredByLine;
	//Server: a player ripped its lines out. None is generated again until a Game Master moves it or
	//gives it another network number.
	bool m_bLinesRippedOut;
	//Server: where its lines attached when they were last generated
	vector m_vWiredAt;

	//Server: the circuit it is on (0: none), as RecomputeCircuits last worked it out
	int m_iCircuit;
	//Every machine: in someone's gear or a vehicle's cargo. The telephone is an inventory item, so it
	//can be picked up and put down elsewhere (CVON_TelephoneNetworkComponent.OnPhoneMoved).
	bool m_bStowed;

	static const int PUT_DOWN_MS = 1000;	// after it leaves someone's gear, before its lines are run to it
	static const float RING_NEAR = 6;		// metres: full ring
	static const float RING_MID = 15;		// quieter
	static const float RING_FAR = 30;		// faint; beyond this, nothing

	//This machine's receiver on the cradle
	protected IEntity m_Handset;
	protected bool m_bRegistered;
	protected RplId m_RegisteredId = RplId.Invalid();
	protected int m_iRegisterTries;

	//==========================================================================================================================================================================
	RplId GetRplId()
	{
		RplComponent rpl = RplComponent.Cast(GetOwner().FindComponent(RplComponent));
		if (!rpl)
			return RplId.Invalid();
		return rpl.Id();
	}

	vector GetLinePoint()
	{
		return GetOwner().CoordToParent(m_vLinePoint);
	}

	bool CanReach(IEntity character, float reach)
	{
		if (!character || !CVON_TelephoneNetworkComponent.IsOnFootAndAlive(character))
			return false;

		return vector.Distance(character.GetOrigin(), GetOwner().GetOrigin()) <= reach;
	}

	//Server
	//==========================================================================================================================================================================
	void SetHolderServer(int playerId)
	{
		if (m_iHolderId == playerId)
			return;

		m_iHolderId = playerId;
		Replication.BumpMe();
		OnHolderChanged();
	}

	void SetPrewiredNetworkServer(int network)
	{
		if (network < 0)
			network = 0;
		if (m_iPrewiredNetwork == network)
			return;

		int previous = m_iPrewiredNetwork;
		m_iPrewiredNetwork = network;
		Replication.BumpMe();

		CVON_TelephoneNetworkComponent phoneNetwork = CVON_TelephoneNetworkComponent.GetInstance();
		if (phoneNetwork)
			phoneNetwork.OnPrewiredNetworkChanged(this, previous);
	}

	//Server: ring on every machine that has this telephone
	void RingServer()
	{
		Rpc(RpcDo_Ring);
		if (!System.IsConsoleApp())
			RpcDo_Ring();
	}

	//The ring is a plain sound, not a positioned one, so it comes in three loudnesses picked by how far
	//the listener is from the telephone
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_Ring()
	{
		if (m_bStowed || !GetOwner())
			return;

		float distance = AudioSystem.GetDistance(GetOwner().GetOrigin());
		if (distance <= RING_NEAR)
			AudioSystem.PlaySound("{6C1D0E7A93B54F28}UI/sounds/PhoneRing_Near.wav");
		else if (distance <= RING_MID)
			AudioSystem.PlaySound("{B47A29E1D05C8F63}UI/sounds/PhoneRing_Mid.wav");
		else if (distance <= RING_FAR)
			AudioSystem.PlaySound("{2E95C8B3F6A1047D}UI/sounds/PhoneRing_Far.wav");
	}

	//Every machine: picked up into someone's gear, or put down again
	protected void OnParentSlotChanged(InventoryStorageSlot oldSlot, InventoryStorageSlot newSlot)
	{
		m_bStowed = newSlot != null;
		if (m_Handset && !System.IsConsoleApp())
			PlaceHandset();

		if (!Replication.IsServer())
			return;

		GetGame().GetCallqueue().Remove(OnPutDown);
		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		if (!network)
			return;

		if (m_bStowed)
			network.OnPhoneStowed(this);
		else
			GetGame().GetCallqueue().CallLater(OnPutDown, PUT_DOWN_MS, false);
	}

	protected void OnPutDown()
	{
		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		if (network && !m_bStowed)
			network.OnPhoneMoved(this);
	}

	//Every machine
	//==========================================================================================================================================================================
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!GetGame() || !GetGame().InPlayMode())
			return;

		//A moment for the game mode and our replication id to exist
		GetGame().GetCallqueue().CallLater(Register, 250, false);
	}

	protected void Register()
	{
		if (m_bRegistered || !GetOwner())
			return;

		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		RplId id = GetRplId();
		if (!network || id == RplId.Invalid())
		{
			m_iRegisterTries++;
			if (m_iRegisterTries < 20)
				GetGame().GetCallqueue().CallLater(Register, 500, false);
			else if (!network)
				Print("CVON telephone: no CVON_TelephoneNetworkComponent on the game mode, this telephone does nothing", LogLevel.WARNING);
			else
				Print("CVON telephone: no replication id (RplComponent missing or disabled), this telephone does nothing", LogLevel.WARNING);
			return;
		}

		m_bRegistered = true;
		m_RegisteredId = id;

		InventoryItemComponent item = InventoryItemComponent.Cast(GetOwner().FindComponent(InventoryItemComponent));
		if (item)
		{
			m_bStowed = item.GetParentSlot() != null;
			item.m_OnParentSlotChangedInvoker.Insert(OnParentSlotChanged);
		}

		network.RegisterPhone(this);
		Print("CVON telephone: registered at " + GetOwner().GetOrigin().ToString(), LogLevel.NORMAL);
		if (!System.IsConsoleApp())
			SpawnHandset();
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(Register);
			GetGame().GetCallqueue().Remove(RetryPlaceHandset);
			GetGame().GetCallqueue().Remove(OnPutDown);
		}

		//Next frame: by then it has either gone with the telephone or is left over
		if (m_Handset && GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().CallLater(DeleteHandset, 0, false, m_Handset);

		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		if (m_bRegistered && network)
			network.UnregisterPhone(this, m_RegisteredId);

		super.OnDelete(owner);
	}

	protected static void DeleteHandset(IEntity handset)
	{
		if (handset)
			SCR_EntityHelper.DeleteEntityAndChildren(handset);
	}

	protected void SpawnHandset()
	{
		if (m_Handset)
			return;

		if (m_sHandsetPrefab == "")
		{
			Print("CVON telephone: no receiver prefab set (m_sHandsetPrefab)", LogLevel.WARNING);
			return;
		}

		Resource resource = Resource.Load(m_sHandsetPrefab);
		if (!resource || !resource.IsValid())
		{
			Print("CVON telephone: receiver prefab didn't load: " + m_sHandsetPrefab, LogLevel.WARNING);
			return;
		}

		IEntity owner = GetOwner();
		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		owner.GetWorldTransform(params.Transform);

		m_Handset = GetGame().SpawnEntityPrefabLocal(resource, owner.GetWorld(), params);
		if (m_Handset)
			PlaceHandset();
	}

	protected void OnHolderChanged()
	{
		if (System.IsConsoleApp() || !m_bRegistered)
			return;

		//Gone with the last holder's character
		if (!m_Handset)
		{
			SpawnHandset();
			return;
		}
		PlaceHandset();
	}

	static const int HELD_RETRY_MS = 3000;

	protected void RetryPlaceHandset()
	{
		if (m_Handset && m_iHolderId != 0 && m_Handset.GetParent() != GetGame().GetPlayerManager().GetPlayerControlledEntity(m_iHolderId))
			PlaceHandset();
	}

	//On the cradle, in the holder's hand, or hidden when the holder's character isn't on this machine
	protected void PlaceHandset()
	{
		IEntity parent = m_Handset.GetParent();
		if (parent)
			parent.RemoveChild(m_Handset, true);

		vector transform[4];
		if (m_iHolderId == 0)
		{
			if (m_bStowed)
			{
				GetOwner().AddChild(m_Handset, -1, EAddChildFlags.AUTO_TRANSFORM);
				m_Handset.ClearFlags(EntityFlags.VISIBLE, true);
				return;
			}

			GetOwner().AddChild(m_Handset, -1, EAddChildFlags.AUTO_TRANSFORM);
			Math3D.AnglesToMatrix(m_vHandsetAngles, transform);
			transform[3] = m_vHandsetOffset;
			m_Handset.SetLocalTransform(transform);
			m_Handset.SetFlags(EntityFlags.VISIBLE, true);
			//The telephone never moves, so nothing else tells the scene where the receiver now is: without
			//this it is still culled as if it were where the hand last held it
			m_Handset.Update();
			return;
		}

		IEntity holder = GetGame().GetPlayerManager().GetPlayerControlledEntity(m_iHolderId);
		int bone = -1;
		if (holder && holder.GetAnimation())
			bone = holder.GetAnimation().GetBoneIndex(m_sHeldBone);
		if (bone == -1)
		{
			//Their character is not on this machine (too far away, or still arriving): look again later
			m_Handset.ClearFlags(EntityFlags.VISIBLE, true);
			GetGame().GetCallqueue().Remove(RetryPlaceHandset);
			GetGame().GetCallqueue().CallLater(RetryPlaceHandset, HELD_RETRY_MS, false);
			return;
		}

		holder.AddChild(m_Handset, bone, EAddChildFlags.AUTO_TRANSFORM);
		Math3D.AnglesToMatrix(m_vHeldAngles, transform);
		transform[3] = m_vHeldOffset;
		m_Handset.SetLocalTransform(transform);
		m_Handset.SetFlags(EntityFlags.VISIBLE, true);
		m_Handset.Update();
	}
}
