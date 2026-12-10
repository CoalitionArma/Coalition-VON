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
	int m_iRemaining;
	//Server: laid by the game between two pre-wired telephones (WirePrewired), not by a player
	bool m_bGenerated;
	//Server: the spool this wire came off is gone (used up when the line was connected or ran out), so
	//connecting it again does not cost another one
	bool m_bSpoolSpent;
	//Server: ticks its carrier has gone without the spool in hand (-1: laying from a vehicle)
	int m_iLowered;
	ref array<vector> m_aNodes = {};

	//This machine's wire pieces, by segment index (CVON_TelephoneNetworkComponent.RefreshLine)
	ref map<int, IEntity> m_mSegments = new map<int, IEntity>();

	bool IsConnected()
	{
		return m_PhoneB != RplId.Invalid();
	}

	bool IsLive()
	{
		return IsConnected() && m_iCutSegment < 0;
	}

	bool IsLooseEnd()
	{
		return !IsConnected() && m_iCarrierId == 0;
	}

	int GetSegmentCount()
	{
		return m_aNodes.Count() - 1;
	}
}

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

class CVON_PhoneLineAnySpoolPredicate: InventorySearchPredicate
{
	//A spool that is on its way out (just used up) and must not be found again
	IEntity m_Exclude;

	void CVON_PhoneLineAnySpoolPredicate()
	{
		QueryComponentTypes.Insert(CVON_PhoneLineSpoolComponent);
	}

	override protected bool IsMatch(BaseInventoryStorageComponent storage, IEntity item, array<GenericComponent> queriedComponents, array<BaseItemAttributeData> queriedAttributes)
	{
		return item != m_Exclude;
	}
}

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
//client has it whatever the distance: far telephones and far talkers aren't streamed in.
//Telephones joined by whole lines, or sharing a pre-wired network number, form one circuit
//(SCR_VONController.UpdateMembership reads GetPlayerCircuit).
//==========================================================================================================================================================================
class CVON_TelephoneNetworkComponent: SCR_BaseGameModeComponent
{
	[Attribute("1", desc: "Laying, picking up and repairing a phone line needs a phone line spool held in the hand. The spool is used up when its line is connected or runs out.")]
	bool m_bLineNeedsSpool;

	[Attribute("500", desc: "Metres of wire on one spool. A line that runs out lies on the ground until someone carries on with another spool.", params: "50 5000 50")]
	int m_iSpoolLength;

	[Attribute("1000", desc: "Telephones on the same pre-wired network get a phone line laid between them by the game when they are no further apart than this (metres). It is a line like any other: it can be cut, repaired and ripped out. Further apart than this, or with 0 here, they are connected without a line.", params: "0 5000 50")]
	int m_iPrewiredLineRange;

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
	static const int MAX_NODES = 1000;
	static const int MOVE_SLACK = 50;  			// metres a telephone can be moved and keep its lines; further, they stay behind
	static const int LOWERED_TICKS = 40;		// ticks (20 s) a carrier on foot may go without the spool in hand
	static const int LOWERED_SECONDS = 20;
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
	protected bool m_bMoveHooked;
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

		if (m_bMoveHooked)
		{
			SCR_EditableEntityCore core = SCR_EditableEntityCore.Cast(SCR_EditableEntityCore.GetInstance(SCR_EditableEntityCore));
			if (core)
				core.Event_OnEntityTransformChangedServer.Remove(OnEditableEntityMoved);
		}
		super.OnDelete(owner);
	}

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

	//==========================================================================================================================================================================
	void RegisterPhone(CVON_TelephoneComponent phone)
	{
		if (m_aPhones.Contains(phone))
			return;

		m_aPhones.Insert(phone);
		if (!Replication.IsServer())
			return;

		phone.m_vWiredAt = phone.GetLinePoint();
		HookMoves();
		WirePrewired(phone.m_iPrewiredNetwork);
		RecomputeCircuits();
	}

	void UnregisterPhone(CVON_TelephoneComponent phone, RplId phoneId)
	{
		m_aPhones.RemoveItem(phone);
		if (!Replication.IsServer())
			return;

		if (phoneId != RplId.Invalid())
			DetachLinesOf(phoneId, true);
		WirePrewired(phone.m_iPrewiredNetwork);
		RecomputeCircuits();
	}

	void OnPrewiredNetworkChanged(CVON_TelephoneComponent phone, int previousNetwork)
	{
		if (!Replication.IsServer() || !m_aPhones.Contains(phone))
			return;

		RewirePhone(phone);
		WirePrewired(previousNetwork);
		RecomputeCircuits();
	}

	//==========================================================================================================================================================================
	//Server: takes this telephone's generated lines up and lays them again from where it is now
	protected void RewirePhone(CVON_TelephoneComponent phone)
	{
		RemoveGeneratedLinesOf(phone.GetRplId());
		phone.m_bPrewiredByLine = false;
		phone.m_bLinesRippedOut = false;
		phone.m_vWiredAt = phone.GetLinePoint();
		WirePrewired(phone.m_iPrewiredNetwork);
	}

	protected void RemoveGeneratedLinesOf(RplId phoneId)
	{
		for (int i = m_aLines.Count() - 1; i >= 0; i--)
		{
			CVON_PhoneLine line = m_aLines[i];
			if (line.m_bGenerated && (line.m_PhoneA == phoneId || line.m_PhoneB == phoneId))
				RemoveLine(line);
		}
	}

	//Server: lays the missing lines of a pre-wired network. Shortest first, between telephones no wire
	//joins yet (whole or cut, laid by a player or by us), so every telephone ends up on the network's wire
	//and no loop is laid. Telephones out of range of the rest stay connected without a line.
	protected void WirePrewired(int network)
	{
		if (network <= 0 || m_iPrewiredLineRange <= 0)
			return;

		array<CVON_TelephoneComponent> phones = {};
		map<int, int> parent = new map<int, int>();
		foreach (CVON_TelephoneComponent phone: m_aPhones)
		{
			if (!phone)
				continue;

			int id = phone.GetRplId();
			if (id == RplId.Invalid())
				continue;

			parent.Set(id, id);
			//Lines a player ripped out stay out
			if (phone.m_iPrewiredNetwork == network && !phone.m_bLinesRippedOut && !phone.m_bStowed)
				phones.Insert(phone);
		}

		foreach (CVON_PhoneLine laid: m_aLines)
		{
			if (laid.IsConnected() && parent.Contains(laid.m_PhoneA) && parent.Contains(laid.m_PhoneB))
				Union(parent, laid.m_PhoneA, laid.m_PhoneB);
		}

		int count = phones.Count();
		float rangeSq = m_iPrewiredLineRange * m_iPrewiredLineRange;
		while (m_aLines.Count() < MAX_LINES)
		{
			CVON_TelephoneComponent bestA = null;
			CVON_TelephoneComponent bestB = null;
			float best = rangeSq;
			for (int a = 0; a < count; a++)
			{
				int rootA = FindRoot(parent, phones[a].GetRplId());
				vector pointA = phones[a].GetLinePoint();
				for (int b = a + 1; b < count; b++)
				{
					float distanceSq = vector.DistanceSq(pointA, phones[b].GetLinePoint());
					if (distanceSq > best || FindRoot(parent, phones[b].GetRplId()) == rootA)
						continue;

					best = distanceSq;
					bestA = phones[a];
					bestB = phones[b];
				}
			}
			if (!bestA)
				break;

			CVON_PhoneLine line = new CVON_PhoneLine();
			line.m_iId = m_iNextLineId;
			m_iNextLineId++;
			line.m_PhoneA = bestA.GetRplId();
			line.m_PhoneB = bestB.GetRplId();
			line.m_bGenerated = true;
			FillGeneratedNodes(line, bestA.GetLinePoint(), bestB.GetLinePoint());
			m_aLines.Insert(line);
			Rpc(RpcDo_LineGenerated, line.m_iId, line.m_PhoneA, line.m_PhoneB, line.m_aNodes[0], line.m_aNodes[line.m_aNodes.Count() - 1]);
			OnLineChanged(line);

			Union(parent, line.m_PhoneA, line.m_PhoneB);
			bestA.m_bPrewiredByLine = true;
			bestB.m_bPrewiredByLine = true;
		}

		//Nothing in range to be wired to: connected without a line, as the far telephones are
		foreach (CVON_TelephoneComponent lone: phones)
		{
			if (!HasLines(lone.GetRplId()))
				lone.m_bPrewiredByLine = false;
		}
	}

	//Every machine: the wire of a generated line, straight from one telephone to the other and following
	//the ground in between. Each machine works the nodes out for itself from the two ends, the ground
	//being the same everywhere, so a long line costs one message instead of one per node.
	protected void FillGeneratedNodes(CVON_PhoneLine line, vector start, vector end)
	{
		line.m_aNodes.Clear();
		line.m_aNodes.Insert(start);

		int pieces = Math.Ceil(vector.Distance(start, end) / NODE_SPACING);
		if (pieces > MAX_NODES - 1)
			pieces = MAX_NODES - 1;

		BaseWorld world = GetGame().GetWorld();
		for (int i = 1; i < pieces; i++)
		{
			float fraction = i;
			fraction = fraction / pieces;
			vector node = vector.Lerp(start, end, fraction);
			node[1] = world.GetSurfaceY(node[0], node[2]) + WIRE_HEIGHT;
			line.m_aNodes.Insert(node);
		}
		line.m_aNodes.Insert(end);
	}

	//Server: a Game Master moved something. Telephones are checked by position, not by the entity that
	//moved: one moved inside a composition is reported as its composition.
	protected void HookMoves()
	{
		if (m_bMoveHooked)
			return;

		SCR_EditableEntityCore core = SCR_EditableEntityCore.Cast(SCR_EditableEntityCore.GetInstance(SCR_EditableEntityCore));
		if (!core)
			return;

		m_bMoveHooked = true;
		core.Event_OnEntityTransformChangedServer.Insert(OnEditableEntityMoved);
	}

	protected void OnEditableEntityMoved(SCR_EditableEntityComponent editableEntity, vector prevTransform[4])
	{
		foreach (CVON_TelephoneComponent phone: m_aPhones)
		{
			if (phone)
				OnPhoneMoved(phone);
		}
	}

	//Server: this telephone may have been moved (by a Game Master, or picked up and put down again).
	//Lines laid by players follow it up to MOVE_SLACK metres: the wire is run on from where it attached
	//to where the telephone is now. Further than that they stay behind as loose ends. Generated lines
	//are laid again.
	void OnPhoneMoved(CVON_TelephoneComponent phone)
	{
		if (!Replication.IsServer() || phone.m_bStowed || !m_aPhones.Contains(phone))
			return;

		vector point = phone.GetLinePoint();
		float moved = vector.Distance(point, phone.m_vWiredAt);
		if (moved < 0.1)
			return;

		RplId phoneId = phone.GetRplId();
		int extraNodes = Math.Ceil(moved / MAX_SEGMENT);
		for (int i = m_aLines.Count() - 1; i >= 0; i--)
		{
			CVON_PhoneLine line = m_aLines[i];
			if (line.m_bGenerated || (line.m_PhoneA != phoneId && line.m_PhoneB != phoneId))
				continue;

			if (moved > MOVE_SLACK || line.m_aNodes.Count() + extraNodes > MAX_NODES)
			{
				DetachLine(line, phoneId);
				continue;
			}

			//The wire is run on from the line's last node, so a line that starts here is turned round first
			bool startsHere = line.m_PhoneA == phoneId;
			if (startsHere)
				ReverseLine(line);

			int remaining = line.m_iRemaining;
			AppendNodes(line, point);
			line.m_iRemaining = remaining;

			if (startsHere)
				ReverseLine(line);
		}

		RewirePhone(phone);
		RecomputeCircuits();
	}

	void OnPhoneStowed(CVON_TelephoneComponent phone)
	{
		if (!Replication.IsServer() || !m_aPhones.Contains(phone))
			return;

		//Its receiver is hung up. The lines players laid stay on it until it is put down (OnPhoneMoved);
		//generated ones are taken up, and the telephones it joined are wired to each other.
		phone.SetHolderServer(0);
		RemoveGeneratedLinesOf(phone.GetRplId());
		WirePrewired(phone.m_iPrewiredNetwork);
		RecomputeCircuits();
	}

	//Server: takes a line off this telephone and leaves the wire where it lies, its loose end at the
	//telephone, to be picked up with a spool and connected again. A line that had not reached a second
	//telephone has nothing left to hold it and goes.
	protected void DetachLine(CVON_PhoneLine line, RplId phoneId)
	{
		if (!line.IsConnected())
		{
			RemoveLine(line);
			return;
		}

		//The loose end is always the last node
		if (line.m_PhoneA == phoneId)
			ReverseLine(line);

		line.m_PhoneB = RplId.Invalid();
		line.m_iCarrierId = 0;
		line.m_bGenerated = false;
		line.m_bSpoolSpent = true;
		//Enough slack to connect it again nearby without a fresh spool
		if (line.m_iRemaining < MOVE_SLACK)
			line.m_iRemaining = MOVE_SLACK;
		SendLineState(line);
	}

	//Server: detaches every line on this telephone. removeGenerated: lines the game laid are taken up
	//instead (the telephone is gone or moved, and WirePrewired lays them again).
	protected void DetachLinesOf(RplId phoneId, bool removeGenerated)
	{
		for (int i = m_aLines.Count() - 1; i >= 0; i--)
		{
			CVON_PhoneLine line = m_aLines[i];
			if (line.m_PhoneA != phoneId && line.m_PhoneB != phoneId)
				continue;

			if (removeGenerated && line.m_bGenerated)
				RemoveLine(line);
			else
				DetachLine(line, phoneId);
		}
	}

	//Server: turns a line round on every machine, so its first telephone and node become its last
	protected void ReverseLine(CVON_PhoneLine line)
	{
		ApplyLineReverse(line.m_iId);
		Rpc(RpcDo_LineReverse, line.m_iId);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_LineReverse(int lineId)
	{
		ApplyLineReverse(lineId);
	}

	protected void ApplyLineReverse(int lineId)
	{
		CVON_PhoneLine line = FindLine(lineId);
		if (!line)
			return;

		ClearSegments(line);

		int count = line.m_aNodes.Count();
		for (int i = 0; i < count / 2; i++)
		{
			line.m_aNodes.SwapItems(i, count - 1 - i);
		}

		RplId first = line.m_PhoneA;
		line.m_PhoneA = line.m_PhoneB;
		line.m_PhoneB = first;
		if (line.m_iCutSegment >= 0)
			line.m_iCutSegment = line.GetSegmentCount() - 1 - line.m_iCutSegment;
		OnLineChanged(line);
	}

	//==========================================================================================================================================================================
	void RecomputeCircuits()
	{
		if (!Replication.IsServer())
			return;

		//A pre-wired telephone that got a generated line (WirePrewired) talks through that wire only. The
		//others on its network number are joined to it, or to each other, without one.
		map<int, int> parent = new map<int, int>();
		map<int, int> networkAnchor = new map<int, int>();
		foreach (CVON_TelephoneComponent wired: m_aPhones)
		{
			if (!wired)
				continue;

			int wiredId = wired.GetRplId();
			if (wiredId == RplId.Invalid())
				continue;

			parent.Set(wiredId, wiredId);
			if (wired.m_iPrewiredNetwork > 0 && wired.m_bPrewiredByLine && !networkAnchor.Contains(wired.m_iPrewiredNetwork))
				networkAnchor.Set(wired.m_iPrewiredNetwork, wiredId);
		}

		foreach (CVON_TelephoneComponent unwired: m_aPhones)
		{
			if (!unwired || unwired.m_iPrewiredNetwork <= 0 || unwired.m_bPrewiredByLine)
				continue;

			int unwiredId = unwired.GetRplId();
			if (unwiredId == RplId.Invalid())
				continue;

			int anchor;
			if (networkAnchor.Find(unwired.m_iPrewiredNetwork, anchor))
				Union(parent, anchor, unwiredId);
			else
				networkAnchor.Set(unwired.m_iPrewiredNetwork, unwiredId);
		}

		foreach (CVON_PhoneLine line: m_aLines)
		{
			if (line.IsLive() && parent.Contains(line.m_PhoneA) && parent.Contains(line.m_PhoneB))
				Union(parent, line.m_PhoneA, line.m_PhoneB);
		}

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
			if (!phone)
				continue;

			int circuit = 0;
			int id = phone.GetRplId();
			if (parent.Contains(id))
			{
				int root = FindRoot(parent, id);
				if (size.Get(root) > 1)
					circuit = root;
			}
			phone.m_iCircuit = circuit;
			if (phone.m_iHolderId == 0)
				continue;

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
		if (!Replication.IsServer() || !user || !phone || phone.m_bStowed)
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
			//A pre-wired telephone's generated lines are not laid again behind the player's back
			if (phone.m_bPrewiredByLine)
				phone.m_bLinesRippedOut = true;
			DetachLinesOf(phone.GetRplId(), false);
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
		if (playerId == 0)
			return;

		StartTick();

		//Someone came on the line: every telephone on the circuit whose receiver is down rings
		if (phone.m_iCircuit == 0)
			return;

		foreach (CVON_TelephoneComponent other: m_aPhones)
		{
			if (other && other != phone && other.m_iCircuit == phone.m_iCircuit && other.m_iHolderId == 0 && !other.m_bStowed)
				other.RingServer();
		}
	}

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
				Notify(playerId, "#CVON-Hint_AlreadyLinked");
				return;
			}

			AppendNodes(carried, phone.GetLinePoint());
			carried.m_PhoneB = phoneId;
			carried.m_iCarrierId = 0;
			carried.m_iLowered = 0;
			SendLineState(carried);
			RecomputeCircuits();
			//Wire that was laid before and left on the ground has had its spool already
			if (!carried.m_bSpoolSpent)
				UseUpSpool(user);
			carried.m_bSpoolSpent = true;
			Notify(playerId, "#CVON-Hint_LineConnected");
			return;
		}

		if (m_aLines.Count() >= MAX_LINES)
		{
			Notify(playerId, "#CVON-Hint_TooManyLines");
			return;
		}

		if (!HoldsSpool(user))
		{
			Notify(playerId, "#CVON-Hint_HoldSpoolToLay");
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
		Notify(playerId, "#CVON-Hint_LayingStart", line.m_iRemaining);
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
			if (!line.IsLive() || !HoldsEntrenchingTool(user))
				return;

			//A little slack over what the player's own game measured
			if (DistanceToSegment(user.GetOrigin(), line.m_aNodes[segment], line.m_aNodes[segment + 1]) > CUT_REACH + 1.5)
				return;

			line.m_iCutSegment = segment;
			SendLineState(line);
			RecomputeCircuits();
			Notify(playerId, "#CVON-Hint_LineCut");
			return;
		}

		if (!HoldsSpool(user))
		{
			Notify(playerId, "#CVON-Hint_HoldSpool");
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
			{
				line.m_iRemaining += m_iSpoolLength;
				line.m_bSpoolSpent = false;
			}

			line.m_iCarrierId = playerId;
			line.m_iLowered = 0;
			SendLineState(line);
			StartTick();
			Notify(playerId, "#CVON-Hint_LayingLeft", line.m_iRemaining);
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

	//text: a string table id; param fills its %1
	protected void Notify(int playerId, string text, int param = 0, int param2 = 0)
	{
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (controller)
			controller.CVON_PhoneHint(text, param, param2);
	}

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

	protected IEntity UseUpSpool(IEntity character)
	{
		if (!m_bLineNeedsSpool)
			return null;

		IEntity spool = FindAnySpool(character, null);
		if (!spool)
			return null;

		InventoryStorageManagerComponent inventory = InventoryStorageManagerComponent.Cast(character.FindComponent(InventoryStorageManagerComponent));
		if (!inventory || !inventory.TryDeleteItem(spool))
			RplComponent.DeleteRplEntity(spool, false);
		return spool;
	}

	//Any machine: a phone line spool this character has. The one in their hand first, then one in
	//their gear, then, from a vehicle seat, one in the vehicle's cargo. exclude: a spool not to find.
	IEntity FindAnySpool(IEntity character, IEntity exclude)
	{
		if (!character)
			return null;

		IEntity held = FindHeldSpool(character);
		if (held && held != exclude)
			return held;

		CVON_PhoneLineAnySpoolPredicate predicate = new CVON_PhoneLineAnySpoolPredicate();
		predicate.m_Exclude = exclude;

		InventoryStorageManagerComponent inventory = InventoryStorageManagerComponent.Cast(character.FindComponent(InventoryStorageManagerComponent));
		if (inventory)
		{
			IEntity carried = inventory.FindItem(predicate, EStoragePurpose.PURPOSE_ANY);
			if (carried)
				return carried;
		}

		BaseCompartmentSlot seat = CVON_VehicleComms.GetSeat(character);
		if (!seat || !seat.GetOwner())
			return null;

		IEntity vehicle = seat.GetOwner().GetRootParent();
		InventoryStorageManagerComponent cargo = InventoryStorageManagerComponent.Cast(vehicle.FindComponent(InventoryStorageManagerComponent));
		if (!cargo)
			return null;

		return cargo.FindItem(predicate, EStoragePurpose.PURPOSE_ANY);
	}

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
		bool seated = CVON_VehicleComms.GetSeat(carrier) != null;
		if (HoldsSpool(carrier))
		{
			line.m_iLowered = 0;
		}
		else if (!FindAnySpool(carrier, null))
		{
			DropEnd(line);
			Notify(carrierId, "#CVON-Hint_SpoolPutAway");
			return;
		}
		else if (seated)
		{
			//From a vehicle seat the spool only has to be on board: in their gear or in the cargo
			if (line.m_iLowered != -1)
				Notify(carrierId, "#CVON-Hint_LayingFromVehicle");
			line.m_iLowered = -1;
		}
		else
		{
			//On foot the hand lets go of it to climb, vault or get out of a vehicle: time to take it up again
			if (line.m_iLowered < 0)
				line.m_iLowered = 0;
			line.m_iLowered++;
			if (line.m_iLowered == 1)
				Notify(carrierId, "#CVON-Hint_SpoolLowered", LOWERED_SECONDS);
			if (line.m_iLowered > LOWERED_TICKS)
			{
				DropEnd(line);
				Notify(carrierId, "#CVON-Hint_SpoolPutAway");
				return;
			}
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

		int before = line.m_iRemaining;
		AppendNodes(line, position);
		if (line.m_iRemaining > 0 && line.m_aNodes.Count() < MAX_NODES)
		{
			if (before / 100 != line.m_iRemaining / 100)
				Notify(carrierId, "#CVON-Hint_LayingLeft", line.m_iRemaining);
			return;
		}

		IEntity used = UseUpSpool(carrier);
		line.m_bSpoolSpent = true;

		//In a vehicle the next spool on board carries straight on
		if (seated && m_bLineNeedsSpool && line.m_aNodes.Count() < MAX_NODES && FindAnySpool(carrier, used))
		{
			line.m_iRemaining = line.m_iRemaining + m_iSpoolLength;
			line.m_bSpoolSpent = false;
			Notify(carrierId, "#CVON-Hint_NextSpool", line.m_iRemaining);
			return;
		}

		DropEnd(line);
		Notify(carrierId, "#CVON-Hint_SpoolEmpty");
	}

	void HandleLineStatus(int playerId)
	{
		CVON_PhoneLine line = GetCarriedLine(playerId);
		if (!Replication.IsServer() || !line)
			return;

		float laid = 0;
		int segments = line.GetSegmentCount();
		for (int i = 0; i < segments; i++)
		{
			laid += vector.Distance(line.m_aNodes[i], line.m_aNodes[i + 1]);
		}

		int remaining = line.m_iRemaining;
		if (remaining < 0)
			remaining = 0;
		int laidMetres = Math.Round(laid);
		Notify(playerId, "#CVON-Hint_LayingStatus", laidMetres, remaining);
	}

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
		line.m_iLowered = 0;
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
	protected void RpcDo_LineGenerated(int lineId, RplId phoneA, RplId phoneB, vector start, vector end)
	{
		if (FindLine(lineId))
			return;

		CVON_PhoneLine line = new CVON_PhoneLine();
		line.m_iId = lineId;
		line.m_PhoneA = phoneA;
		line.m_PhoneB = phoneB;
		FillGeneratedNodes(line, start, end);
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
			SCR_HintManagerComponent.ShowCustomHint(WidgetManager.Translate("#CVON-Hint_ReceiverHungUp"), "Coalition VON", 2);
			return;
		}

		if (circuit == 0)
		{
			if (previous > 0)
				SCR_HintManagerComponent.ShowCustomHint(WidgetManager.Translate("#CVON-Hint_LineDead"), "Coalition VON", 4);
			else
				SCR_HintManagerComponent.ShowCustomHint(WidgetManager.Translate("#CVON-Hint_NoLine"), "Coalition VON", 4);
			return;
		}

		SCR_HintManagerComponent.ShowCustomHint(WidgetManager.Translate("#CVON-Hint_OnTheLine"), "Coalition VON", 4);
	}
}
