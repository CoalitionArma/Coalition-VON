//What a player asks the server to do at a telephone (SCR_PlayerController.CVON_PhoneRequest)
enum CVON_EPhoneRequest
{
	HANDSET,	//pick up or hang up the receiver
	LINE,		//start a line here, connect the line we carry, or reel it back in at the phone it came from
	DISCONNECT	//rip out every line on this phone
}

//What a player asks the server to do at a piece of phone line (SCR_PlayerController.CVON_PhoneLineRequest)
enum CVON_EPhoneLineRequest
{
	CUT,
	REPAIR,
	PICK_UP_END
}

//One phone line: wire laid on the ground from telephone A, to telephone B once it's connected
class CVON_PhoneLine
{
	int m_iId;
	RplId m_PhoneA = RplId.Invalid();
	RplId m_PhoneB = RplId.Invalid();
	//The player laying it (0: nobody; with no phone B it's a loose end lying on the ground)
	int m_iCarrierId;
	//The segment (node i to i + 1) that was cut out, -1 when whole
	int m_iCutSegment = -1;
	//Metres of wire left to lay
	int m_iRemaining;
	ref array<vector> m_aNodes = {};

	//This machine's wire pieces, by segment index (CVON_TelephoneNetworkComponent.RefreshLine)
	ref map<int, IEntity> m_mSegments = new map<int, IEntity>();

	bool IsConnected()
	{
		return m_PhoneB != RplId.Invalid();
	}

	//Carries speech between its two telephones
	bool IsLive()
	{
		return IsConnected() && m_iCutSegment < 0;
	}

	//Lying on the ground, waiting for someone to pick it up and carry on
	bool IsLooseEnd()
	{
		return !IsConnected() && m_iCarrierId == 0;
	}

	int GetSegmentCount()
	{
		return m_aNodes.Count() - 1;
	}
}

//Finds the phone line spool someone holds in their hand
class CVON_PhoneLineSpoolPredicate: InventorySearchPredicate
{
	void CVON_PhoneLineSpoolPredicate()
	{
		QueryComponentTypes.Insert(CVON_PhoneLineSpoolComponent);
	}

	override protected bool IsMatch(BaseInventoryStorageComponent storage, IEntity item, array<GenericComponent> queriedComponents, array<BaseItemAttributeData> queriedAttributes)
	{
		CVON_PhoneLineSpoolComponent spool = CVON_PhoneLineSpoolComponent.Cast(queriedComponents[0]);
		return spool && spool.GetMode() == EGadgetMode.IN_HAND;
	}
}

//Finds the entrenching tool someone holds in their hand
class CVON_HeldEntrenchingToolPredicate: InventorySearchPredicate
{
	void CVON_HeldEntrenchingToolPredicate()
	{
		QueryComponentTypes.Insert(SCR_CampaignBuildingGadgetToolComponent);
	}

	override protected bool IsMatch(BaseInventoryStorageComponent storage, IEntity item, array<GenericComponent> queriedComponents, array<BaseItemAttributeData> queriedAttributes)
	{
		SCR_CampaignBuildingGadgetToolComponent tool = SCR_CampaignBuildingGadgetToolComponent.Cast(queriedComponents[0]);
		return tool && tool.GetMode() == EGadgetMode.IN_HAND;
	}
}

class CVON_TelephoneNetworkComponentClass: SCR_BaseGameModeComponentClass
{
}

//Field telephones (CVON_TelephoneComponent) and the phone lines between them. On the game mode so every
//client has it whatever the distance: a phone two kilometres away isn't streamed in, and neither is the
//player talking into it.
//
//Party line: telephones joined by whole phone lines, or sharing a pre-wired network number, form one
//circuit. Everyone holding a receiver on a circuit hears everyone else on it, as on a vehicle intercom
//(SCR_VONController.UpdateMembership reads GetPlayerCircuit).
//
//Laying a line: "Lay Phone Line From Here" at a telephone takes a spool from the player's inventory. The
//server then drops a node behind them every few metres until they use "Connect Phone Line" at another
//telephone. The wire is drawn on each client from those nodes, only near the camera.
//==========================================================================================================================================================================
class CVON_TelephoneNetworkComponent: SCR_BaseGameModeComponent
{
	[Attribute("1", desc: "Laying, picking up and repairing a phone line needs a phone line spool held in the hand. The spool is used up when its line is connected or runs out.")]
	bool m_bLineNeedsSpool;

	[Attribute("500", desc: "Metres of wire on one spool. A line that runs out lies on the ground until someone carries on with another spool.", params: "50 5000 50")]
	int m_iSpoolLength;

	[Attribute("{D6B2E4F8A1C35791}Prefabs/Props/Military/Telephone/PhoneLine_Segment.et", UIWidgets.ResourceNamePicker, desc: "One piece of wire, a metre long along its Z axis; stretched between two nodes", params: "et")]
	ResourceName m_sSegmentPrefab;

	static const float NODE_SPACING = 5;		// metres the carrier walks before the next node drops
	static const float MAX_SEGMENT = 10;		// longest piece of wire; a longer gap (a vehicle) gets nodes in between
	static const float MAX_LAY_JUMP = 150;		// further than this from the last node in one tick: they teleported, drop the line
	static const float PHONE_REACH = 3;			// metres from a telephone to use it
	static const float HANDSET_CORD = 3;		// metres before the cord pulls the receiver out of your hand
	static const float LINE_REACH = 4;			// metres from a dropped end or a cut to pick it up or repair it
	static const float CUT_REACH = 1.5;			// metres from the wire itself to cut it with an entrenching tool
	static const float WIRE_HEIGHT = 0.02;		// metres above the ground
	static const int MAX_NODES = 600;
	static const int MAX_LINES = 64;
	static const int TICK_MS = 500;				// server: receiver cords and line laying
	static const int RENDER_MS = 1000;			// client: which wire pieces exist
	static const float RENDER_SHOW = 200;		// metres from the camera a wire piece appears
	static const float RENDER_HIDE = 250;		// and goes again

	//Who holds a receiver, and the circuit their telephone is on (0: no line). Parallel arrays.
	[RplProp(onRplName: "OnPhoneUsersChanged")]
	ref array<int> m_aPhoneUserIds = {};
	[RplProp(onRplName: "OnPhoneUsersChanged")]
	ref array<int> m_aPhoneUserCircuits = {};

	//Every machine: all phone lines (RPCs below, RplSave for players who join later)
	ref array<ref CVON_PhoneLine> m_aLines = {};

	//Every machine: the telephones that exist here (all of them on the server)
	ref array<CVON_TelephoneComponent> m_aPhones = {};

	protected int m_iNextLineId = 1;
	protected bool m_bTicking;
	protected bool m_bRendering;
	protected ref Resource m_SegmentResource;
	//Our own circuit when last told (-1: not holding a receiver), so the hint shows once per change
	protected int m_iLastLocalCircuit = -1;

	protected static CVON_TelephoneNetworkComponent s_Instance;

	//==========================================================================================================================================================================
	static CVON_TelephoneNetworkComponent GetInstance()
	{
		return s_Instance;
	}

	void CVON_TelephoneNetworkComponent(IEntityComponentSource src, IEntity ent, IEntity parent)
	{
		s_Instance = this;
	}

	override void OnDelete(IEntity owner)
	{
		if (s_Instance == this)
			s_Instance = null;

		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(Tick);
			GetGame().GetCallqueue().Remove(RefreshSegments);
		}
		super.OnDelete(owner);
	}

	//Lookups, every machine
	//==========================================================================================================================================================================
	//The circuit this player's receiver is on: 0 when they hold none, or their telephone has no line
	int GetPlayerCircuit(int playerId)
	{
		int index = m_aPhoneUserIds.Find(playerId);
		if (index < 0 || index >= m_aPhoneUserCircuits.Count())
			return 0;
		return m_aPhoneUserCircuits[index];
	}

	bool IsHoldingReceiver(int playerId)
	{
		return m_aPhoneUserIds.Contains(playerId);
	}

	CVON_PhoneLine FindLine(int lineId)
	{
		foreach (CVON_PhoneLine line: m_aLines)
		{
			if (line.m_iId == lineId)
				return line;
		}
		return null;
	}

	//The line this player is laying, or null
	CVON_PhoneLine GetCarriedLine(int playerId)
	{
		if (playerId == 0)
			return null;

		foreach (CVON_PhoneLine line: m_aLines)
		{
			if (line.m_iCarrierId == playerId)
				return line;
		}
		return null;
	}

	bool HasLines(RplId phoneId)
	{
		foreach (CVON_PhoneLine line: m_aLines)
		{
			if (line.m_PhoneA == phoneId || line.m_PhoneB == phoneId)
				return true;
		}
		return false;
	}

	protected CVON_PhoneLine FindLineBetween(RplId phoneA, RplId phoneB)
	{
		foreach (CVON_PhoneLine line: m_aLines)
		{
			if (!line.IsConnected())
				continue;
			if ((line.m_PhoneA == phoneA && line.m_PhoneB == phoneB) || (line.m_PhoneA == phoneB && line.m_PhoneB == phoneA))
				return line;
		}
		return null;
	}

	protected CVON_TelephoneComponent GetHeldPhone(int playerId)
	{
		foreach (CVON_TelephoneComponent phone: m_aPhones)
		{
			if (phone && phone.m_iHolderId == playerId)
				return phone;
		}
		return null;
	}

	//Telephones
	//==========================================================================================================================================================================
	void RegisterPhone(CVON_TelephoneComponent phone)
	{
		if (m_aPhones.Contains(phone))
			return;

		m_aPhones.Insert(phone);
		if (Replication.IsServer())
			RecomputeCircuits();
	}

	void UnregisterPhone(CVON_TelephoneComponent phone, RplId phoneId)
	{
		m_aPhones.RemoveItem(phone);
		if (!Replication.IsServer())
			return;

		//Its lines go with it
		if (phoneId != RplId.Invalid())
			RemoveLinesOf(phoneId);
		RecomputeCircuits();
	}

	//Server: who can hear whom. Telephones joined by whole lines or a shared pre-wired network number are
	//one circuit; a telephone on its own is on none.
	//==========================================================================================================================================================================
	void RecomputeCircuits()
	{
		if (!Replication.IsServer())
			return;

		map<int, int> parent = new map<int, int>();
		map<int, int> networkFirst = new map<int, int>();
		foreach (CVON_TelephoneComponent phone: m_aPhones)
		{
			if (!phone)
				continue;

			int id = phone.GetRplId();
			if (id == RplId.Invalid())
				continue;

			parent.Set(id, id);
			if (phone.m_iPrewiredNetwork <= 0)
				continue;

			int first;
			if (networkFirst.Find(phone.m_iPrewiredNetwork, first))
				Union(parent, first, id);
			else
				networkFirst.Set(phone.m_iPrewiredNetwork, id);
		}

		foreach (CVON_PhoneLine line: m_aLines)
		{
			if (line.IsLive() && parent.Contains(line.m_PhoneA) && parent.Contains(line.m_PhoneB))
				Union(parent, line.m_PhoneA, line.m_PhoneB);
		}

		//How many telephones on each circuit
		map<int, int> size = new map<int, int>();
		foreach (int id, int unused: parent)
		{
			int root = FindRoot(parent, id);
			size.Set(root, size.Get(root) + 1);
		}

		m_aPhoneUserIds.Clear();
		m_aPhoneUserCircuits.Clear();
		foreach (CVON_TelephoneComponent phone: m_aPhones)
		{
			if (!phone || phone.m_iHolderId == 0)
				continue;

			int circuit = 0;
			int id = phone.GetRplId();
			if (parent.Contains(id))
			{
				int root = FindRoot(parent, id);
				if (size.Get(root) > 1)
					circuit = root;
			}
			m_aPhoneUserIds.Insert(phone.m_iHolderId);
			m_aPhoneUserCircuits.Insert(circuit);
		}
		Replication.BumpMe();

		//A hosting player gets no replication callback
		if (!System.IsConsoleApp())
			OnPhoneUsersChanged();
	}

	protected int FindRoot(map<int, int> parent, int id)
	{
		int guard = 0;
		while (guard < 256)
		{
			int next = parent.Get(id);
			if (next == id)
				return id;
			id = next;
			guard++;
		}
		return id;
	}

	protected void Union(map<int, int> parent, int a, int b)
	{
		int rootA = FindRoot(parent, a);
		int rootB = FindRoot(parent, b);
		if (rootA != rootB)
			parent.Set(rootB, rootA);
	}

	//Server: requests from players (validated here; sent by SCR_PlayerController)
	//==========================================================================================================================================================================
	void HandlePhoneRequest(int playerId, IEntity user, CVON_TelephoneComponent phone, int request)
	{
		if (!Replication.IsServer() || !user || !phone)
			return;

		if (request == CVON_EPhoneRequest.HANDSET)
		{
			//Hanging up works from anywhere the cord reaches
			if (phone.m_iHolderId == playerId)
			{
				SetHolder(phone, 0);
				return;
			}

			if (phone.m_iHolderId != 0 || !phone.CanReach(user, PHONE_REACH))
				return;

			//One receiver at a time
			CVON_TelephoneComponent held = GetHeldPhone(playerId);
			if (held)
				held.SetHolderServer(0);
			SetHolder(phone, playerId);
			return;
		}

		if (!phone.CanReach(user, PHONE_REACH))
			return;

		if (request == CVON_EPhoneRequest.DISCONNECT)
		{
			RemoveLinesOf(phone.GetRplId());
			RecomputeCircuits();
			return;
		}

		if (request == CVON_EPhoneRequest.LINE)
			HandleLineAtPhone(playerId, user, phone);
	}

	protected void SetHolder(CVON_TelephoneComponent phone, int playerId)
	{
		phone.SetHolderServer(playerId);
		RecomputeCircuits();
		if (playerId != 0)
			StartTick();
	}

	//Start a line here, connect the one we carry, or reel it back in at the telephone it came from
	protected void HandleLineAtPhone(int playerId, IEntity user, CVON_TelephoneComponent phone)
	{
		RplId phoneId = phone.GetRplId();
		if (phoneId == RplId.Invalid())
			return;

		CVON_PhoneLine carried = GetCarriedLine(playerId);
		if (carried)
		{
			if (carried.m_PhoneA == phoneId)
			{
				RemoveLine(carried);
				return;
			}

			if (FindLineBetween(carried.m_PhoneA, phoneId))
			{
				Notify(playerId, "These two telephones already have a line between them.");
				return;
			}

			AppendNodes(carried, phone.GetLinePoint());
			carried.m_PhoneB = phoneId;
			carried.m_iCarrierId = 0;
			SendLineState(carried);
			RecomputeCircuits();
			UseUpSpool(user);
			Notify(playerId, "Phone line connected.");
			return;
		}

		if (m_aLines.Count() >= MAX_LINES)
		{
			Notify(playerId, "There are too many phone lines already.");
			return;
		}

		if (!HoldsSpool(user))
		{
			Notify(playerId, "Hold a phone line spool in your hand to lay a line.");
			return;
		}

		CVON_PhoneLine line = new CVON_PhoneLine();
		line.m_iId = m_iNextLineId;
		m_iNextLineId++;
		line.m_PhoneA = phoneId;
		line.m_iCarrierId = playerId;
		line.m_iRemaining = m_iSpoolLength;
		line.m_aNodes.Insert(phone.GetLinePoint());
		m_aLines.Insert(line);
		Rpc(RpcDo_LineCreate, line.m_iId, line.m_PhoneA, line.m_aNodes[0], line.m_iCarrierId, line.m_iRemaining);
		OnLineChanged(line);
		StartTick();
		Notify(playerId, string.Format("Laying phone line: %1 m of wire. Keep the spool in your hand, walk to another telephone and connect it.", line.m_iRemaining));
	}

	void HandleLineRequest(int playerId, IEntity user, int lineId, int segment, int request)
	{
		if (!Replication.IsServer() || !user)
			return;

		CVON_PhoneLine line = FindLine(lineId);
		if (!line || segment < 0 || segment >= line.GetSegmentCount())
			return;

		if (!IsOnFootAndAlive(user) || !IsNearSegment(user.GetOrigin(), line, segment))
			return;

		if (request == CVON_EPhoneLineRequest.CUT)
		{
			//Only a connected line carries anything worth cutting, and it takes an entrenching tool
			if (!line.IsLive() || !HoldsEntrenchingTool(user))
				return;

			//A little slack over what the player's own game measured
			if (DistanceToSegment(user.GetOrigin(), line.m_aNodes[segment], line.m_aNodes[segment + 1]) > CUT_REACH + 1.5)
				return;

			line.m_iCutSegment = segment;
			SendLineState(line);
			RecomputeCircuits();
			Notify(playerId, "Phone line cut.");
			return;
		}

		//The rest is wire work: it needs the spool in hand
		if (!HoldsSpool(user))
		{
			Notify(playerId, "Hold a phone line spool in your hand.");
			return;
		}

		if (request == CVON_EPhoneLineRequest.REPAIR)
		{
			if (line.m_iCutSegment < 0 || Math.AbsInt(segment - line.m_iCutSegment) > 1)
				return;

			line.m_iCutSegment = -1;
			SendLineState(line);
			RecomputeCircuits();
			return;
		}

		if (request == CVON_EPhoneLineRequest.PICK_UP_END)
		{
			if (!line.IsLooseEnd() || segment != line.GetSegmentCount() - 1 || GetCarriedLine(playerId))
				return;

			//Run out: the spool in hand is a fresh one
			if (line.m_iRemaining < NODE_SPACING)
				line.m_iRemaining += m_iSpoolLength;

			line.m_iCarrierId = playerId;
			SendLineState(line);
			StartTick();
			Notify(playerId, string.Format("Laying phone line: %1 m of wire left.", line.m_iRemaining));
		}
	}

	protected bool IsNearSegment(vector position, CVON_PhoneLine line, int segment)
	{
		vector a = line.m_aNodes[segment];
		vector b = line.m_aNodes[segment + 1];
		float reach = LINE_REACH + vector.Distance(a, b) * 0.5;
		return vector.Distance(position, (a + b) * 0.5) <= reach;
	}

	static bool IsOnFootAndAlive(IEntity character)
	{
		ChimeraCharacter chimera = ChimeraCharacter.Cast(character);
		if (!chimera || CVON_VehicleComms.GetSeat(character))
			return false;

		CharacterControllerComponent controller = chimera.GetCharacterController();
		return controller && controller.GetLifeState() == ECharacterLifeState.ALIVE;
	}

	protected void Notify(int playerId, string text)
	{
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (controller)
			controller.CVON_PhoneHint(text);
	}

	//Spools
	//==========================================================================================================================================================================
	//Any machine: what this character holds in their gadget hand. The character controller replicates it,
	//so the server and every client agree, whoever controls the character.
	static IEntity GetHeldGadget(IEntity character)
	{
		ChimeraCharacter chimera = ChimeraCharacter.Cast(character);
		if (!chimera)
			return null;

		CharacterControllerComponent controller = chimera.GetCharacterController();
		if (!controller)
			return null;

		return controller.GetAttachedGadgetAtLeftHandSlot();
	}

	//Any machine: the phone line spool this character holds in their hand, or null
	IEntity FindHeldSpool(IEntity character)
	{
		IEntity held = GetHeldGadget(character);
		if (held && held.FindComponent(CVON_PhoneLineSpoolComponent))
			return held;

		//Not in the hand slot (yet): a spool whose own state says it is held
		if (!character)
			return null;

		InventoryStorageManagerComponent inventory = InventoryStorageManagerComponent.Cast(character.FindComponent(InventoryStorageManagerComponent));
		if (!inventory)
			return null;

		CVON_PhoneLineSpoolPredicate predicate = new CVON_PhoneLineSpoolPredicate();
		return inventory.FindItem(predicate, EStoragePurpose.PURPOSE_ANY);
	}

	bool HoldsSpool(IEntity character)
	{
		return !m_bLineNeedsSpool || FindHeldSpool(character) != null;
	}

	//Server: the wire on this spool is all in the line now
	protected void UseUpSpool(IEntity character)
	{
		if (!m_bLineNeedsSpool)
			return;

		IEntity spool = FindHeldSpool(character);
		if (!spool)
			return;

		InventoryStorageManagerComponent inventory = InventoryStorageManagerComponent.Cast(character.FindComponent(InventoryStorageManagerComponent));
		if (!inventory || !inventory.TryDeleteItem(spool))
			RplComponent.DeleteRplEntity(spool, false);
	}

	//Any machine: an entrenching tool in this character's hand
	bool HoldsEntrenchingTool(IEntity character)
	{
		if (!character)
			return false;

		IEntity held = GetHeldGadget(character);
		if (held && held.FindComponent(SCR_CampaignBuildingGadgetToolComponent))
			return true;

		InventoryStorageManagerComponent inventory = InventoryStorageManagerComponent.Cast(character.FindComponent(InventoryStorageManagerComponent));
		if (!inventory)
			return false;

		CVON_HeldEntrenchingToolPredicate predicate = new CVON_HeldEntrenchingToolPredicate();
		return inventory.FindItem(predicate, EStoragePurpose.PURPOSE_ANY) != null;
	}

	//Distance from a point to the piece of wire between two nodes
	static float DistanceToSegment(vector point, vector a, vector b)
	{
		vector ab = b - a;
		float lengthSq = ab.LengthSq();
		if (lengthSq < 0.0001)
			return vector.Distance(point, a);

		float along = Math.Clamp(vector.Dot(point - a, ab) / lengthSq, 0, 1);
		return vector.Distance(point, a + ab * along);
	}

	//This machine: the piece of a working line under this position, for cutting it. False when no
	//connected, uncut line runs within CUT_REACH.
	bool FindLineToCut(vector position, out int lineId, out int segment)
	{
		float best = CUT_REACH;
		bool found = false;
		foreach (CVON_PhoneLine line: m_aLines)
		{
			if (!line.IsLive())
				continue;

			int segments = line.GetSegmentCount();
			for (int i = 0; i < segments; i++)
			{
				float distance = DistanceToSegment(position, line.m_aNodes[i], line.m_aNodes[i + 1]);
				if (distance > best)
					continue;

				best = distance;
				lineId = line.m_iId;
				segment = i;
				found = true;
			}
		}
		return found;
	}

	//This machine: the wire work on offer at this position for someone holding a spool, nearest first: a
	//dropped line to pick up by its end, or a cut to repair. False when there is none within reach.
	bool FindLineWork(vector position, int playerId, out int lineId, out int segment, out int request)
	{
		float best = LINE_REACH * LINE_REACH;
		bool found = false;
		foreach (CVON_PhoneLine line: m_aLines)
		{
			int segments = line.GetSegmentCount();
			if (segments < 1)
				continue;

			int candidate = -1;
			int candidateRequest;
			if (line.IsLooseEnd())
			{
				//One line at a time
				if (GetCarriedLine(playerId))
					continue;
				candidate = segments - 1;
				candidateRequest = CVON_EPhoneLineRequest.PICK_UP_END;
			}
			else if (line.m_iCutSegment >= 0 && line.m_iCutSegment < segments)
			{
				candidate = line.m_iCutSegment;
				candidateRequest = CVON_EPhoneLineRequest.REPAIR;
			}
			if (candidate < 0)
				continue;

			//The loose end itself, or the middle of the gap
			vector point = line.m_aNodes[candidate + 1];
			if (candidateRequest == CVON_EPhoneLineRequest.REPAIR)
				point = (line.m_aNodes[candidate] + line.m_aNodes[candidate + 1]) * 0.5;

			float distanceSq = vector.DistanceSq(position, point);
			if (distanceSq > best)
				continue;

			best = distanceSq;
			lineId = line.m_iId;
			segment = candidate;
			request = candidateRequest;
			found = true;
		}
		return found;
	}

	//Server: receiver cords and line laying, twice a second while anyone holds a receiver or lays a line
	//==========================================================================================================================================================================
	protected void StartTick()
	{
		if (m_bTicking)
			return;

		m_bTicking = true;
		GetGame().GetCallqueue().CallLater(Tick, TICK_MS, true);
	}

	protected void Tick()
	{
		bool busy = false;
		bool holdersChanged = false;
		PlayerManager playerManager = GetGame().GetPlayerManager();

		//The cord only reaches so far, and the receiver drops when its holder dies, is knocked out, gets in
		//a vehicle or leaves
		foreach (CVON_TelephoneComponent phone: m_aPhones)
		{
			if (!phone || phone.m_iHolderId == 0)
				continue;

			if (phone.CanReach(playerManager.GetPlayerControlledEntity(phone.m_iHolderId), HANDSET_CORD))
			{
				busy = true;
				continue;
			}
			phone.SetHolderServer(0);
			holdersChanged = true;
		}
		if (holdersChanged)
			RecomputeCircuits();

		foreach (CVON_PhoneLine line: m_aLines)
		{
			if (line.m_iCarrierId == 0)
				continue;

			busy = true;
			TickLaying(line, playerManager);
		}

		//A line dropped with nothing laid yet
		for (int i = m_aLines.Count() - 1; i >= 0; i--)
		{
			if (m_aLines[i].IsLooseEnd() && m_aLines[i].GetSegmentCount() < 1)
				RemoveLine(m_aLines[i]);
		}

		if (busy)
			return;

		m_bTicking = false;
		GetGame().GetCallqueue().Remove(Tick);
	}

	protected void TickLaying(CVON_PhoneLine line, PlayerManager playerManager)
	{
		IEntity carrier = playerManager.GetPlayerControlledEntity(line.m_iCarrierId);
		ChimeraCharacter chimera = ChimeraCharacter.Cast(carrier);
		if (!chimera || !chimera.GetCharacterController() || chimera.GetCharacterController().GetLifeState() != ECharacterLifeState.ALIVE)
		{
			DropEnd(line);
			return;
		}

		int carrierId = line.m_iCarrierId;
		if (!HoldsSpool(carrier))
		{
			DropEnd(line);
			Notify(carrierId, "You put the spool away: the end of the phone line is on the ground. Pick it up with a spool in your hand to carry on.");
			return;
		}

		vector position = GetLayPoint(carrier);
		float distance = vector.Distance(position, line.m_aNodes[line.m_aNodes.Count() - 1]);
		if (distance < NODE_SPACING)
			return;

		if (distance > MAX_LAY_JUMP)
		{
			DropEnd(line);
			return;
		}

		AppendNodes(line, position);
		if (line.m_iRemaining > 0 && line.m_aNodes.Count() < MAX_NODES)
			return;

		UseUpSpool(carrier);
		DropEnd(line);
		Notify(carrierId, "The spool is empty. Pick up the end of the line with another spool in your hand to carry on.");
	}

	//Where the wire meets the ground under its carrier (from a vehicle seat: the ground below)
	protected vector GetLayPoint(IEntity carrier)
	{
		vector position = carrier.GetOrigin();
		if (CVON_VehicleComms.GetSeat(carrier))
			position[1] = GetGame().GetWorld().GetSurfaceY(position[0], position[2]);
		position[1] = position[1] + WIRE_HEIGHT;
		return position;
	}

	//Lays the wire from the line's last node to the target, in pieces no longer than MAX_SEGMENT
	protected void AppendNodes(CVON_PhoneLine line, vector target)
	{
		vector last = line.m_aNodes[line.m_aNodes.Count() - 1];
		float distance = vector.Distance(last, target);
		if (distance < 0.05)
			return;

		BaseWorld world = GetGame().GetWorld();
		int pieces = Math.Ceil(distance / MAX_SEGMENT);
		for (int i = 1; i <= pieces; i++)
		{
			vector node = target;
			if (i < pieces)
			{
				float fraction = i;
				fraction = fraction / pieces;
				node = vector.Lerp(last, target, fraction);
				//Over a rise in between rather than through it
				float ground = world.GetSurfaceY(node[0], node[2]) + WIRE_HEIGHT;
				if (node[1] < ground)
					node[1] = ground;
			}
			line.m_aNodes.Insert(node);
			Rpc(RpcDo_LineNode, line.m_iId, line.m_aNodes.Count() - 1, node);
		}
		int used = Math.Ceil(distance);
		line.m_iRemaining = line.m_iRemaining - used;
		OnLineChanged(line);
	}

	protected void DropEnd(CVON_PhoneLine line)
	{
		line.m_iCarrierId = 0;
		SendLineState(line);
	}

	protected void RemoveLinesOf(RplId phoneId)
	{
		for (int i = m_aLines.Count() - 1; i >= 0; i--)
		{
			CVON_PhoneLine line = m_aLines[i];
			if (line.m_PhoneA == phoneId || line.m_PhoneB == phoneId)
				RemoveLine(line);
		}
	}

	protected void RemoveLine(CVON_PhoneLine line)
	{
		bool wasLive = line.IsLive();
		int lineId = line.m_iId;
		ApplyLineRemove(lineId);
		Rpc(RpcDo_LineRemove, lineId);
		if (wasLive)
			RecomputeCircuits();
	}

	protected void SendLineState(CVON_PhoneLine line)
	{
		Rpc(RpcDo_LineState, line.m_iId, line.m_PhoneB, line.m_iCarrierId, line.m_iCutSegment, line.m_iRemaining);
		OnLineChanged(line);
	}

	//Server to every client: phone lines
	//==========================================================================================================================================================================
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_LineCreate(int lineId, RplId phoneA, vector start, int carrierId, int remaining)
	{
		if (FindLine(lineId))
			return;

		CVON_PhoneLine line = new CVON_PhoneLine();
		line.m_iId = lineId;
		line.m_PhoneA = phoneA;
		line.m_iCarrierId = carrierId;
		line.m_iRemaining = remaining;
		line.m_aNodes.Insert(start);
		m_aLines.Insert(line);
		OnLineChanged(line);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_LineNode(int lineId, int index, vector node)
	{
		CVON_PhoneLine line = FindLine(lineId);
		if (!line)
			return;

		//Already have it: it came with the lines sent when we joined
		if (index < line.m_aNodes.Count())
			return;

		//One went missing: better a straight piece across the gap than every later piece in the wrong place
		while (line.m_aNodes.Count() < index)
			line.m_aNodes.Insert(node);

		line.m_aNodes.Insert(node);
		OnLineChanged(line);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_LineState(int lineId, RplId phoneB, int carrierId, int cutSegment, int remaining)
	{
		CVON_PhoneLine line = FindLine(lineId);
		if (!line)
			return;

		line.m_PhoneB = phoneB;
		line.m_iCarrierId = carrierId;
		line.m_iCutSegment = cutSegment;
		line.m_iRemaining = remaining;
		OnLineChanged(line);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_LineRemove(int lineId)
	{
		ApplyLineRemove(lineId);
	}

	protected void ApplyLineRemove(int lineId)
	{
		CVON_PhoneLine line = FindLine(lineId);
		if (!line)
			return;

		ClearSegments(line);
		m_aLines.RemoveItem(line);
	}

	//Players who join later get the lines as they stand. The first node of a line is sent whole, the rest
	//as centimetre steps from the node before (16 bits an axis: half the size, and exact to the centimetre).
	//==========================================================================================================================================================================
	static const int NODE_STEP_MAX = 32767;		// cm: a step never comes near it, pieces are MAX_SEGMENT long at most

	override bool RplSave(ScriptBitWriter writer)
	{
		writer.WriteInt(m_aLines.Count());
		foreach (CVON_PhoneLine line: m_aLines)
		{
			writer.WriteInt(line.m_iId);
			writer.WriteRplId(line.m_PhoneA);
			writer.WriteRplId(line.m_PhoneB);
			writer.WriteInt(line.m_iCarrierId);
			writer.WriteInt(line.m_iCutSegment);
			writer.WriteInt(line.m_iRemaining);

			int nodeCount = line.m_aNodes.Count();
			writer.WriteInt(nodeCount);
			if (nodeCount == 0)
				continue;

			//Steps are taken from where the reader will be, so the rounding never adds up along the line
			vector reached = line.m_aNodes[0];
			writer.WriteVector(reached);
			for (int n = 1; n < nodeCount; n++)
			{
				vector node = line.m_aNodes[n];
				for (int axis = 0; axis < 3; axis++)
				{
					int step = Math.Round((node[axis] - reached[axis]) * 100);
					step = Math.ClampInt(step, -NODE_STEP_MAX, NODE_STEP_MAX);
					writer.WriteIntRange(step, -NODE_STEP_MAX, NODE_STEP_MAX);
					reached[axis] = reached[axis] + step * 0.01;
				}
			}
		}
		return true;
	}

	override bool RplLoad(ScriptBitReader reader)
	{
		//Anything that reached us before the full picture is replaced by it
		foreach (CVON_PhoneLine old: m_aLines)
			ClearSegments(old);
		m_aLines.Clear();

		int lineCount;
		reader.ReadInt(lineCount);
		for (int i = 0; i < lineCount; i++)
		{
			CVON_PhoneLine line = new CVON_PhoneLine();
			reader.ReadInt(line.m_iId);
			reader.ReadRplId(line.m_PhoneA);
			reader.ReadRplId(line.m_PhoneB);
			reader.ReadInt(line.m_iCarrierId);
			reader.ReadInt(line.m_iCutSegment);
			reader.ReadInt(line.m_iRemaining);

			int nodeCount;
			reader.ReadInt(nodeCount);
			if (nodeCount > 0)
			{
				vector reached;
				reader.ReadVector(reached);
				line.m_aNodes.Insert(reached);
				for (int n = 1; n < nodeCount; n++)
				{
					for (int axis = 0; axis < 3; axis++)
					{
						int step;
						reader.ReadIntRange(step, -NODE_STEP_MAX, NODE_STEP_MAX);
						reached[axis] = reached[axis] + step * 0.01;
					}
					line.m_aNodes.Insert(reached);
				}
			}
			m_aLines.Insert(line);
		}

		if (lineCount > 0)
			StartRendering();
		return true;
	}

	//This machine: drawing the wire. Each line is a row of local wire pieces, one per segment, that exist
	//only near the camera. Checked once a second, and straight away for a line that just changed.
	//==========================================================================================================================================================================
	protected void OnLineChanged(CVON_PhoneLine line)
	{
		if (System.IsConsoleApp())
			return;

		StartRendering();
		vector eye;
		if (GetCameraPosition(eye))
			RefreshLine(line, eye);
	}

	protected void StartRendering()
	{
		if (m_bRendering || System.IsConsoleApp())
			return;

		m_bRendering = true;
		GetGame().GetCallqueue().CallLater(RefreshSegments, RENDER_MS, true);
	}

	protected bool GetCameraPosition(out vector position)
	{
		BaseWorld world = GetGame().GetWorld();
		if (!world)
			return false;

		vector camera[4];
		world.GetCurrentCamera(camera);
		position = camera[3];
		return true;
	}

	protected void RefreshSegments()
	{
		if (m_aLines.IsEmpty())
		{
			m_bRendering = false;
			GetGame().GetCallqueue().Remove(RefreshSegments);
			return;
		}

		vector eye;
		if (!GetCameraPosition(eye))
			return;

		foreach (CVON_PhoneLine line: m_aLines)
			RefreshLine(line, eye);
	}

	protected void RefreshLine(CVON_PhoneLine line, vector eye)
	{
		float showSq = RENDER_SHOW * RENDER_SHOW;
		float hideSq = RENDER_HIDE * RENDER_HIDE;
		int segments = line.GetSegmentCount();
		for (int i = 0; i < segments; i++)
		{
			IEntity piece;
			line.m_mSegments.Find(i, piece);

			//The cut takes one piece out
			if (i == line.m_iCutSegment)
			{
				if (piece)
				{
					SCR_EntityHelper.DeleteEntityAndChildren(piece);
					line.m_mSegments.Remove(i);
				}
				continue;
			}

			vector a = line.m_aNodes[i];
			vector b = line.m_aNodes[i + 1];
			float distanceSq = vector.DistanceSq((a + b) * 0.5, eye);
			if (piece)
			{
				if (distanceSq > hideSq)
				{
					SCR_EntityHelper.DeleteEntityAndChildren(piece);
					line.m_mSegments.Remove(i);
				}
				continue;
			}

			if (distanceSq > showSq)
				continue;

			piece = SpawnSegment(line, i, a, b);
			if (piece)
				line.m_mSegments.Set(i, piece);
		}
	}

	//One piece of wire: the segment prefab's mesh is a metre long along Z, centred, so it is stretched to
	//the gap between the two nodes
	protected IEntity SpawnSegment(CVON_PhoneLine line, int index, vector a, vector b)
	{
		if (!m_SegmentResource)
			m_SegmentResource = Resource.Load(m_sSegmentPrefab);
		if (!m_SegmentResource || !m_SegmentResource.IsValid())
			return null;

		vector forward = b - a;
		float length = forward.NormalizeSize();
		if (length < 0.01)
			return null;

		vector up = vector.Up;
		if (Math.AbsFloat(forward[1]) > 0.98)
			up = vector.Forward;
		vector right = up * forward;
		right.Normalize();
		up = forward * right;
		up.Normalize();

		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		params.Transform[0] = right;
		params.Transform[1] = up;
		params.Transform[2] = forward * length;
		params.Transform[3] = (a + b) * 0.5;

		IEntity piece = GetGame().SpawnEntityPrefabLocal(m_SegmentResource, GetGame().GetWorld(), params);
		if (!piece)
			return null;

		piece.SetWorldTransform(params.Transform);
		piece.Update();

		CVON_PhoneLineSegmentComponent segment = CVON_PhoneLineSegmentComponent.Cast(piece.FindComponent(CVON_PhoneLineSegmentComponent));
		if (segment)
			segment.Setup(line.m_iId, index);

		return piece;
	}

	protected void ClearSegments(CVON_PhoneLine line)
	{
		foreach (int index, IEntity piece: line.m_mSegments)
		{
			if (piece)
				SCR_EntityHelper.DeleteEntityAndChildren(piece);
		}
		line.m_mSegments.Clear();
	}

	//This machine: tell the player what their receiver is connected to, once per change
	//==========================================================================================================================================================================
	protected void OnPhoneUsersChanged()
	{
		PlayerController controller = GetGame().GetPlayerController();
		if (!controller)
			return;

		int playerId = controller.GetPlayerId();
		int circuit = -1;
		if (IsHoldingReceiver(playerId))
			circuit = GetPlayerCircuit(playerId);

		if (circuit == m_iLastLocalCircuit)
			return;

		int previous = m_iLastLocalCircuit;
		m_iLastLocalCircuit = circuit;
		if (circuit == -1)
		{
			SCR_HintManagerComponent.ShowCustomHint("Receiver hung up", "Coalition VON", 2);
			return;
		}

		if (circuit == 0)
		{
			if (previous > 0)
				SCR_HintManagerComponent.ShowCustomHint("Telephone: the line has gone dead", "Coalition VON", 4);
			else
				SCR_HintManagerComponent.ShowCustomHint("Telephone: no line connected", "Coalition VON", 4);
			return;
		}

		SCR_HintManagerComponent.ShowCustomHint("Telephone: you're on the line", "Coalition VON", 4);
	}
}
