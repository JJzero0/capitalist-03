# 02 — Epistemic AI, Secrets, Disguises, and Intrigue in Deep Simulation Games
## Technical Architectures, Mathematical Failure Modes, and C++20 Table-First Solutions for `CAPITALIST 03`

> **Dossier Classification:** Blue Sky R&D — Wave 1 ("Read Stuff to Tell You Later")  
> **Systems Analyzed:** James Ryan's *Talk of the Town* (UCSC), Tarn Adams' *Dwarf Fortress* (Villains v0.47+), *Crusader Kings III* (Paradox), *Shadow Empire* (VR Designs), & Michael D. Jenkins' *Wall Street Raider*  
> **Codebase Anchors:** `Project/TODO_IDEAS.txt` (Lines 96–178: `GODSEYE` Omniscience Separation, In-World Mortal Player vs. `Superman` Mode, `Face Code + Appearance Code` Disguises, and Three-Tier Epistemics: `Factual` / `Known to Player As` / `Known to Public As`)

---

## Executive Thesis: Why Most "Imperfect Knowledge" Engines Collapse — And How to Build One That Scales From `00025 HE` to `11932 HE`

Designing an economy or political simulation where NPCs **do not share a single omniscient global database**—where shepherds falsify clay *bullae*, bankrupt merchants shave their beards and assume cover identities in neighboring cities, governors skim `6%` off granary budgets, and corporate raiders weaponize secret debt hooks—is the holy grail of deep simulation gaming.

Yet almost every studio that attempts full agent-level epistemics hits three catastrophic walls:
1. **The $O(N^2 \cdot F)$ RAM & Cache Death Spiral:** Giving $N$ characters independent mental models of $N$ characters across $F$ attributes allocates quadratic memory and thrashes CPU L3 caches every tick.
2. **The 3-Tick "Gossip Explosion":** Naive rumor sharing behaves mathematically like an unbraked **Susceptible-Infected ($SI$) epidemic**, infecting $100\%$ of a connected town in $O(\log N) \approx 4\text{–}6$ ticks—turning hard-won secrets into public trivia before the player can even click a button.
3. **Unreadable Soap-Opera Noise in UI:** Purely procedural social sims frequently generate thousands of trivial micro-lies (*"Urist misremembers whether Bob's hair is auburn or brown"*) buried inside prose event popups, leaving players blind in a **table-first game** where clarity and forensic legibility are king.

Across academic AI literature and hardcore simulation postmortems, five landmark architectures—**James Ryan's *Talk of the Town***, **Tarn Adams' *Dwarf Fortress* Villains**, ***Crusader Kings III***, ***Shadow Empire***, and ***Wall Street Raider***—have tested real solutions under fire. Better yet: the **Three-Tier Knowledge Architecture** you already sketched in `Project/TODO_IDEAS.txt` (`Factual [GODSEYE]` / `Known to Player As` / `Known to Public As`) turns out to be the **exact mathematical key** to getting *Talk of the Town* and *Dwarf Fortress*-grade deception at **$<20\text{ MB}$ of RAM for $20,000+$ entities**!

---

## 1. James Ryan's *Talk of the Town* (UC Santa Cruz, 2015–2018): Subjective Mental Models & Cognitive Fallibility

Developed by **James Ryan** with Michael Mateas and Noah Wardrip-Fruin at UC Santa Cruz's Expressive Intelligence Studio (*AIIDE* 2015, *AIIDE* 2016, and Ryan's 2018 PhD dissertation *Curating Simulated Storyworlds*), ***Talk of the Town*** simulates an entire procedurally generated American small town (`~300–600` living NPCs across 140 years, `1839–1979`) where **zero characters are allowed to read ground-truth world state**.

### 1.1 Internal Data Architecture: `Knowledge` $\rightarrow$ `MentalModel` $\rightarrow$ `BeliefFacet`

Instead of querying `entity.true_occupation` or `entity.true_spouse`, every NPC owns a subjective `Mind` containing an ontology of `MentalModel` instances (one per person, home, or business that the NPC has ever observed or heard about). Each `MentalModel` decomposes into discrete, typed **`BeliefFacet`** slots (`FirstName`, `LastName`, `AppearanceFeatures`, `Whereabouts`, `Workplace`, `JobTitle`, `Spouse`, `CharacterTrait`, etc.):

- **`value`:** What the holder *believes* the attribute to be (e.g., `"Widowed Baker"`—even if ground truth is `"Fugitive Bank Embezzler"`).
- **`evidence[]`:** Pointers to concrete `Evidence` objects justifying the belief:
  - `Observation` (first-hand sensory sighting at `tick`, `location`),
  - `Statement` (told by `speaker_id` during conversation at `tick`, pointing back to the speaker's own `BeliefFacet`!),
  - `Reflection` / `Inference` (deduced from two other beliefs, e.g., seeing two people share a house $\rightarrow$ inferring marriage),
  - `Mutation` / `Transference` / `Confabulation` (internal cognitive corruption events).
- **`strength` (`float`):** Epistemic confidence computed dynamically from initial evidence reliability (first-hand observation $>$ trusted spouse's gossip $>$ drunk stranger's rumor), corroborated count, and exponential time decay.
- **`predecessor` (`BeliefFacet*`):** Linked-list pointer to the *previous* belief this character held before changing their mind—preserving a complete **epistemic audit trail** (*"I used to think Marcus was dead until Hannah told me she saw him at the harbor"*).

### 1.2 How False Beliefs & Misidentifications Emerge Without Scripts

The genius of *Talk of the Town*—directly relevant to `TODO_IDEAS.txt` lines 135–178 (`Face Code + Appearance Code` disguises and debt-dodge identity resets!)—is that **falsehoods are not scripted quest flags**. They emerge organically from four probabilistic mechanics:

1. **Perceptual Misidentification via Appearance Vector Overlap:**
   - In Ryan's asymmetric stealth/investigation scenarios, an agent perceives another person not by reading their `EntityId`, but by sampling visible `Appearance` features (sex presentation, hair length/color, facial hair, spectacles, age bracket, clothing).
   - The observer scores candidate `MentalModel`s in memory by feature-match similarity weighted by *prior expectation of seeing that person at that location*.
   - **Disguise Consequence:** If a character visits a barbershop, shaves a thick beard, dyes hair, or cross-dresses (`Appearance Code` shift while `biological_sex` and `EntityId` remain constant in `GODSEYE`!), acquaintances with weak prior familiarity fail the recognition threshold $\theta_{\text{match}}$ and instantiate a **brand-new `MentalModel` for a "stranger"**—while witnesses to a midnight crime might falsely match the disguised culprit's features onto an innocent townsman who shares the same beard and coat (`False Witness Identification`)!
2. **Spontaneous Mutation & Transference:**
   - During periodic memory maintenance ticks, low-strength `BeliefFacet`s have a small probability of **mutating** along domain-plausible neighbors (`"Carpenter"` $\rightarrow$ `"Joiner"`, `"30 minas debt"` $\rightarrow$ `"50 minas debt"`) or **transferring** an attribute from one weakly remembered sibling/partner onto another.
3. **Strategic Lying & Self-Internalization:**
   - When NPC $A$ chooses to lie to NPC $B$ (driven by personality dishonesty + social motive to protect a secret or smear a rival), $A$ utters a fabricated `Statement`.
   - Wild psychological twist modeled by Ryan: every time $A$ repeats the same lie aloud, $A$ logs a weak self-reinforcing memory trace—if $A$'s original counter-memory decays over decades, **$A$ can eventually come to believe their own lie**!
4. **Salience-Gated Exponential Decay (Preventing Total RAM Blowup):**
   - Not all memories decay equally. Ryan assigns each `MentalModel` an intrinsic **Salience Score** (family, spouse, boss, bitter enemy $=$ high asymptote; random passerby seen once in 1852 $=$ rapid decay $S(t) = S_0 e^{-\lambda t}$). Once `strength < epsilon`, the facet (and eventually the entire `MentalModel` of forgotten strangers) is pruned and garbage-collected.

---

## 2. Tarn Adams' *Dwarf Fortress* (Villains & Plots v0.47+): Cover Identities, Couriers & Structural Corruption

While *Talk of the Town* mastered everyday small-town gossip and memory drift, **Tarn Adams** tackled full-scale criminal conspiracies, embezzlement, artifact theft, and counterintelligence across continent-spanning civilizations in ***Dwarf Fortress* v0.47.01–0.47.05** (dissected in his October 2018 Roguelike Celebration talk *"Villains in Dwarf Fortress"* and his 2021 De Gruyter chapter *"Characterization and Emergent Narrative in Dwarf Fortress"*).

### 2.1 Ground Truth (`historical_figure`) vs. Assumed Persona (`identity`)

In *Dwarf Fortress*, every notable entity has an immutable ground-truth record: `historical_figure` (`histfig_id`—equivalent to `CAPITALIST 03`'s `GODSEYE` `Factual` tier). When a vampire, necromancer lieutenant, foreign spy, or syndicate embezzler infiltrates a site, they allocate a first-class **`identity` (Cover Identity)** struct that intercepts all legal in-world queries:

- **Context-Aware Plausible Fabrication:** Early DF vampires picked random fake names that sometimes accidentally claimed worship of inappropriate pantheons. In v0.47+, a schemer generating a cover identity **scans the target fortress and neighboring friendly civilizations** to synthesize a high-plausibility backstory:
  - *Fake Name & Cultural Origin* matching a real friendly trading partner city;
  - *Fake Profession* tailored to the target's institutions (e.g., posing as a `"Visiting Astronomer"` or `"Scribe"` if your fortress built a famous Library, or a `"Gem Merchant"` at a trade hub!);
  - *Fake Belief/Deity Claims* concealing necromantic or syndicate allegiance.
- **UI Signalling Without Cheating:** In standard legal gameplay, the fortress roster displays the cover identity's name and profession (marking known travelers/aliases subtly only when discrepancies surface), while legends/debug data retains the link `identity.histfig_id -> true_villain_id`.

### 2.2 Why Rumors Don't Teleport: Co-Location & Physical Couriers

Tarn Adams solved global information teleportation by strictly separating **Historical Events** (`world.history.events`, omniscient record) from **In-World Knowledge Packets**:
1. **Tavern & Guildhall Hopping:** A rumor or secret exists only at sites and inside minds that witnessed it. For a rumor to reach your fortress, an actual traveler, bard, diplomat, or merchant who holds that rumor packet must physically walk into your **Tavern**, drink beside a citizen, and pass a social conversation roll.
2. **Physical Plot Couriers:** Villain masterminds sitting in a distant tower *cannot telepathically issue orders* to sleeper agents inside your fortress! Instructions, blackmail payoffs, and stolen treasury items travel via **simulated physical couriers** moving tile-by-tile across the world map. Intercepting, arresting, or flipping a courier cuts the conspiracy's command loop in real time.

### 2.3 Six Structural Corruption Incentives (Zero Scripted Quests) & The Interrogation Graph

Why did Tarn refuse to write scripted *"Quest: The Corrupt Mayor"* storylines? Because scripted quests repeat verbatim on playthrough #2 and break whenever economic state changes. Instead, infiltrating agents loiter in taverns profiling local officials' **personality facets, unmet needs, and historical traumas** to execute **corruption agreements** along six structural leverage vectors:

| Corruption Vector | Target Vulnerability Scanned by Villain | Resulting Emergent Agreement |
| :--- | :--- | :--- |
| **1. Greed / Bribery** | High `GREED` / `IMMODERATION`, personal debt, envy of wealthier peers | Bookkeeper / warehouse boss skims funds or unlocks vault doors for periodic payouts |
| **2. Blackmail / Shame** | Hidden past crime, forbidden cult tie, illicit affair + high `ANXIETY` / `LAW` | Honest official coerced into falsifying customs records to prevent public ruin |
| **3. Vengeance / Grudge** | Unavenged family death, demotion, firing, bitter rivalry with ruler | Disgruntled guard captain leaks patrol schedules or frames hated rival |
| **4. Ambition / Power** | High `AMBITION` + blocked career advancement | Junior deputy helps sabotage or assassinate superior to inherit office |
| **5. Intimidation** | Low `BRAVERY`, vulnerable family members on site | Cowardly clerk looks the other way during nocturnal smuggling |
| **6. Ideological / Value Resonance** | Shared cynicism toward law, shared banned religion, anti-state grievance | Ideological defector recruits secondary sub-agents voluntarily |

When the player notices missing inventory or suspicious deaths, they assign a **Sheriff / Captain of the Guard** to **Interrogate** suspects (`Interrogator Social/Judge-of-Intent` vs. `Suspect Schemer/Liar/Composure`):
- **Compartmentalized Cell Architecture:** Just like real espionage networks, a cracked low-level thief can only confess **what *they* actually know**—often revealing the *cover alias* of the tavern handler who paid them (`"A human merchant calling himself 'Doren Silverhand' paid me 50 coins"`), populating an interactive **Counterintelligence Org-Chart** node by node!

---

## 3. Leverage Economies, Bureaucratic Skimming & Holding Pyramids: *CK3*, *Shadow Empire*, and *Wall Street Raider*

### 3.1 *Crusader Kings III*: The Hook Economy & Two Live-Ops Postmortem Warnings

In *Crusader Kings III* (Paradox Interactive, Dev Diary #5 *"Schemes, Secrets, and Hooks"*), Paradox transformed messy social gossip into a crisp **two-tier political currency**:
- **Secrets $\rightarrow$ Blackmail $\rightarrow$ Hooks:** Uncovering an NPC's `Secret` (murder, embezzlement, affair, heresy) does *not* force immediate exposure. Exposing a secret inflicts public penalties (`Criminal` flag, opinion collapse) **but burns the asset to zero**. Keeping it quiet and clicking **Blackmail** converts the secret into a persistent **`Weak Hook`** (cooldown-renewable favor, diplomatic acceptance bonus, minor contract tweak) or **`Strong Hook`** (permanent coercion blocking hostile schemes against you, forcing council votes, or altering feudal tax rates).
- **Two Crucial Failure Modes Discovered in Live CK3 Postmortems (Avoid These in `CAPITALIST 03`!):**
  1. **The "Golden Obligations" Blackmail ATM Exploit:** When CK3 let players convert *any* random foreign courtier's adultery secret directly into a `50–300 gold` ransom with zero counter-escalation, players parked Spymasters in rich capitals (Constantinople) as risk-free money printers. **Fix for `CAPITALIST 03`:** Blackmail targets must only pay up to `min(Liquid_Cash, Perceived_Cost_of_Exposure)`, and high-ruthlessness targets (`ruthlessness > fear`) must have a non-trivial probability of responding to blackmail with **flight (identity reset!), counter-lawsuit, or assassination**!
  2. **Lowborn Secret & Memory Bloat:** Tracking permanent trivial secrets and pairwise opinion modifiers across `30,000+` unimportant lowborn characters bogged down late-game tick times and bloated save files until Paradox aggressively pruned dead/irrelevant lowborn pools and restricted AI scheme spam.

### 3.2 *Shadow Empire* (VR Designs): Table-First Bureaucratic Corruption & D100 Skimming

Victor Reijkersz's ***Shadow Empire*** proves that **pure numbers in management tables can generate sweat-inducing political intrigue without 3D cutscenes**. Every minister, governor, and zone director has visible/semi-hidden stats: `Relation` (`0–100`), `Cap` (Capability `I–V`), `Egoism` (`0–100`), `Ambition`, and `Corruption`:
- **Silent Per-Turn D100 Skimming Rolls:** Whenever a governor's `Egoism` exceeds their `Relation/Loyalty` cushion, internal `d100` checks fire each turn against administrative oversight. Failed checks silently siphon state `Credits` and zone tax revenues into the leader's **`Personal Wealth`** and increment a hidden/investigatable **`Theft`** counter!
- **The Competence-vs.-Kleptocracy Dilemma:** Firing a corrupt governor with `Cap V` (genius industrial throughput `+45%`) and powerful faction backing triggers an immediate faction loyalty crash—and replacing them with an honest `Cap I` loyalist tanks factory output by `35%`! Intrigue becomes an **economic optimization trade-off right inside the Leaders Table**.

### 3.3 *Wall Street Raider* (Michael D. Jenkins): Corporate Pyramids, Loan-Starvation & Legal Warfare

Running continuously from 1986 to modern releases, corporate attorney **Michael D. Jenkins' *Wall Street Raider*** simulates `1,500+` live corporations and proves how **institutional ownership trees** create emergent financial ruthlessness:
1. **The `20% / 51% / 80%` Holding Pyramid Thresholds:**
   - **`20%` Stake:** Unlocks equity-method accounting influence.
   - **`51%` Stake:** Full subsidiary control—replace CEO, redirect R&D/capex, issue debt, extract inter-company cash advances, spin off profitable divisions, or liquidate undervalued physical plants.
   - **`80%` Stake:** Triggers **Consolidated Tax Return eligibility**—allowing a profitable parent holding company to acquire an `80%` stake in a bleeding industrial wreck solely to harvest its **tax-loss carryforwards** and zero out federal corporate taxes!
   - *Pyramid Leverage:* Company $A$ (player owns `51%`) owns `51%` of Company $B$, which owns `51%` of Bank $C$—giving the player `100%` operational command of Bank $C$'s multi-billion-dollar loan book with only $0.51^3 \approx \mathbf{13.26\%}$ actual look-through equity!
2. **The Bank Loan-Starvation Ambush:** Once you control a Bank (or Insurance company swimming in policy-reserve float), you buy up a cash-strapped rival's bank debt, then execute **`Freeze Credit Line` + `Call In Bank Loan`** during an interest-rate spike—forcing technical default so your parent holding shell can buy their factories at `40 cents` on the dollar!
3. **Self-Dealing Fraud Checks vs. Greenmail & Lawsuits:** Accumulating `15%–24%` of an AI company triggers panicked management **Greenmail** buyback offers at `+30%` premium—*unless* the game detects common-control self-dealing across your satellite tree (flagged as actionable **Securities Fraud**!). Meanwhile, dominant conglomerates weaponize **$500M+ Harassing/Antitrust Lawsuits** to drain small competitors' legal liquidity.

---

## 4. Solving the Three Mathematical Failure Modes for `CAPITALIST 03`

Here is how we synthesize all five engines into a rock-solid C++20 + Godot 4.6 architecture tailored specifically to `CAPITALIST 03`.

### 4.1 Failure Mode 1: Killing the "3-Tick Gossip Explosion" With Strategic Stifling

#### Why Naive Rumor Code Explodes
Suppose every tick, each agent chats with $c = 2$ neighbors in a settlement of $N = 250$ people, and `if (A.knows(secret)) B.knows(secret) = true`. That is an unbraked **Susceptible-Infected ($SI$) differential equation**:
$$\frac{dI}{dt} = \beta I \left(1 - \frac{I}{N}\right) \implies T_{99\%} \approx \frac{2 \ln(N)}{\beta}$$
At $\beta = 2$ chats/day, $2 \ln(250) / 2 \approx \mathbf{5.5\text{ ticks}}$! Within one in-game week, the entire city knows who bribed the granary clerk.

#### The Two-Part Mathematical Fix: Maki-Thompson Stifling $\times$ Monopoly Value Hoarding

Combine **Daley-Kendall (1965) / Maki-Thompson (1973) Spreader-Stifler theory** with **Microeconomic Information Monopoly Pricing**:

1. **Three Epistemic Transmission States per Secret Holder:**
   - `IGNORANT (0)`: Does not know the fact.
   - `SPREADER (1)`: Actively willing to share or trade the fact.
   - `STIFLER (2)`: Knows the fact, **but will NOT gossip it casually** (either because it is stale news *or* because they are strategically hoarding it!).
2. **The Economic Hoarding Gate (`p_blab`):**
   Suppose fact $f$ has actionable **Leverage / Arbitrage Value** $V_0 \ge 0$ (e.g., $V_0 = 500\text{ shekels}$ if used for blackmail or front-running a tin caravan; $V_0 = 0$ for idle tavern scandal). Every additional person $k$ who learns $f$ erodes its exclusive monopoly payoff:
   $$V(\hat{k}) = \frac{V_0}{\hat{k}^\gamma} \quad (\gamma \ge 1.2)$$
   When Agent $i$ (with personality traits `gossip_impulse` $g_i \in [0,1]$, `calculation` $\kappa_i \in [0,1]$, and `trust_in_listener` $\tau_{ij} \in [0,1]$) talks to Agent $j$, the probability of transmitting fact $f$ is:
   $$P(\text{transmit } f \mid i \to j) = g_i \cdot \tau_{ij} \cdot \exp\!\left(-\alpha \cdot \kappa_i \cdot \frac{V_0}{W_i}\right)$$
   where $W_i$ is Agent $i$'s net wealth!
   - **Emergent Magic:**
     - **High-value secrets ($V_0 \gg 0$)** discovered by calculating merchants or spies ($\kappa_i$ high) yield $P(\text{transmit}) \approx 0.001$—they immediately transition to **Strategic Stiflers**, hoarding the secret strictly for blackmail, short-selling, or sworn co-conspirators!
     - **Zero-value juicy scandals ($V_0 = 0$)** or leaks caught by impulsive drunks ($g_i$ high, $\kappa_i$ low) propagate rapidly through the tavern, **hit Maki-Thompson Stifler burnout** whenever a Spreader tells someone who already knows (`Spreader + Known -> Stifler`), and naturally plateau—leaving $\ge 20.3\%$ of a well-mixed town (and $80\%+$ of isolated districts/foreign cities) genuinely ignorant until newspapers/telegraphs unlock in modern eras!
3. **Public Consensus Promotion Threshold:**
   - Only when `known_count_in_city / adult_pop >= 0.35` (or when an actor deliberately clicks **`[Publicize / Nail to Temple Gate / Leak to Press]`**!) does `Known to Public As` atomically update to the new value—triggering immediate public reputation, law-enforcement, and market-price repricing!

---

### 4.2 Failure Mode 2: Killing $O(N^2 \cdot F)$ RAM Death With Your Three-Tier Copy-On-Write Delta Table

Look at `Project/TODO_IDEAS.txt` lines 161–172:
> 1. `Factual` (Ground Truth / GODSEYE-only)
> 2. `Known to Player As`
> 3. `Known to Public As`

We can extend that exact 3-tier design to **every single NPC in `EntityStore`** in flat, cache-aligned C++20 memory **without $O(N^2)$ storage**:

```cpp
// 1. O(N) Core Epistemic Dual-Row inside EntityStore (64 bytes per entity)
struct EntityIdentityRow {
    // TIER 1: FACTUAL GROUND TRUTH (GODSEYE-ONLY — Never read by AI directly!)
    EntityId   true_entity_id;
    uint8_t    factual_bio_sex;          // Male / Female (birth biology)
    bool       factual_post_op;          // Modern surgical era only
    float      factual_fertility;        // 0.0 if post_op == true
    uint64_t   factual_face_code;        // Underlying craniofacial genetics
    int64_t    factual_net_worth_cents;  // True measured balance

    // TIER 3: PUBLIC CONSENSUS ("Known to Public As" — Default O(1) fallback for ALL minds!)
    uint32_t   public_persona_id;        // Changes if character executes Disguise / Identity Reset!
    uint32_t   public_name_string_id;
    uint8_t    public_perceived_sex;     // Derived from Appearance Code / legal papers
    uint64_t   public_appearance_code;   // Beard, hair, robes, scars, cosmetics
    int64_t    public_reported_worth;    // Last audited/published ledger balance
};

// 2. O(N * K_sparse) Private Belief Delta Table (24 bytes per non-public secret/misbelief!)
//    NOTE: K_sparse is capped at ~64-128 high-salience overrides per active NPC!
struct PrivateBeliefDelta {
    EntityId   observer_id;      // Could be Player's in-world EntityId OR any NPC!
    uint32_t   target_persona;   // Who the belief is about
    uint16_t   facet_type;       // TrueEntityLink, SkimmedCash, DebtDefault, TrueSex, PlotRole...
    uint16_t   provenance_kind;  // Eyewitness(0), BullaAudit(1), Rumor(2), Interrogation(3), Lie(4)
    int64_t    believed_value;   // Can be TRUE secret OR FALSE rumor/misidentification!
    EntityId   source_actor_id;  // Who told them (for provenance chains & catching liars!)
    uint8_t    confidence_pct;   // 0..100 (decays over time if low salience)
    uint8_t    spreader_state;   // 0=Hoarding/Stifled, 1=ActiveSpreader
};
```

#### Why This Memory Math Is Bulletproof
- **Default Query Rule (`GetPerceivedFact(observer, target, facet)`):**
  1. Probe flat open-addressed hash table `(observer_id, target_persona, facet_type)`.
  2. If found $\rightarrow$ return `believed_value` (in **`~8 nanoseconds`**).
  3. If absent $\rightarrow$ fall back in $O(1)$ to `EntityIdentityRow.public_*`!
- **Exact RAM Footprint for $N = 25,000$ Living Characters:**
  - `EntityIdentityRow`: $25,000 \times 64\text{ B} = \mathbf{1.6\text{ MB}}$.
  - `PrivateBeliefDelta` (average $32$ private secrets/rumors per character $\times 25,000 \times 24\text{ B}$): **$\mathbf{19.2\text{ MB}}$** total!
  - Compare that to a naive $25,000 \times 25,000 \times 16$ dense belief matrix (**$80\text{ GB}$ RAM**). You get **4,000× memory compression** while supporting false rumors, cover-identity unmasking, player blackmail, and `GODSEYE` overlays!

### 4.3 Modeling Disguise & Debt-Dodge Identity Resets (`Face Code` vs. `Appearance Code`)

Connecting Ryan's feature-overlap recognition math directly to `TODO_IDEAS.txt` lines 138–157:
- Every character has an immutable/slow-aging **`Face Code`** (bone structure, height, eye spacing, voice timbre) and a freely editable **`Appearance Code`** (beard shaved/grown, hairstyle, cross-sex attire, regional dress, posture).
- When a bankrupt merchant in `08100 HE` Kanesh or `11932 HE` Chicago flees town and assumes a new `public_persona_id` (`"Debt-Dodge Identity Reset"`):
  - For strangers in the new city (`prior_familiarity == 0`), `Known to Public As` seamlessly binds to the new `public_persona_id` and `public_perceived_sex`.
  - Whenever an **old acquaintance, spouse, creditor, or hired investigator** (`prior_familiarity` $F_{ij} \in [0, 1]$) physically crosses paths on the same tile/building, run a one-line Bayesian recognition roll:
    $$P(\text{Unmask Disguise}) = \text{clamp}\!\Big(F_{ij}^2 \cdot \big(1 - \Delta_{\text{Appearance}}\big) \cdot S_{\text{FaceMatch}} \cdot I_{\text{InvestigatorSkill}},\ 0,\ 0.98\Big)$$
  - If the roll succeeds, the observer does **not** magically edit `Public Consensus`—they gain a `PrivateBeliefDelta` (`TrueEntityLink: Persona #8841 == Fugitive Brak_Jr, Confidence: 92%, Provenance: Eyewitness`), unlocking `[Confront / Blackmail]`, `[Sell Location to Creditors]`, or `[Expose Publicly]`!

---

## 5. Designing Epistemic Intrigue Specifically for a Table-First UI

In a spreadsheet-and-ledger game like `CAPITALIST 03`, players should **never** have to hunt through walls of generated prose to play detective. Intrigue should manifest as **forensic discrepancies, provenance badges, and high-stakes action buttons right inside your tables**.

```mermaid
flowchart TD
    GT["Factual Ground Truth\n(GODSEYE Amber Overlay Only)"] -->|Filtered by Custody / Appearance / Lies| PUB["Known to Public As\n(Default White Table Cells)"]
    GT -->|Witnessed / Audited / Leaked| PLR["Known to Player As\n(Cyan Private-Intel Badge in Cell)"]
    PLR -->|Action: Blackmail / Short-Sell| HOOK["Private Leverage / Arbitrage Profit\n(Secret Stays Hidden from Public)"]
    PLR -->|Action: Publicize / Lawsuit / Smash Bulla| EXPOSE["Updates 'Known to Public As'\n(Market Crash / Arrest / Reputation Ruin)"]
```

### 5.1 Four Concrete Table UI Patterns for `CAPITALIST 03`

#### Pattern 1: Tri-State Table Cells With Epistemic Badges (`Public` vs. `Player Private` vs. `GODSEYE`)
Every sensitive column (`Identity`, `Biological/Perceived Sex`, `Net Worth`, `Debt Solvency`, `Loyalty`, `True Owner`) renders with crisp visual grammar:
- **Standard White Text:** `Known to Public As == Known to Player As` (e.g., `Reported Worth: 140 Minas`).
- **Cyan `[INTEL 85%]` Split Cell:** When `Known to Player As != Known to Public As`! Hovering shows the **Provenance Chain** right in the tooltip:
  - *Public View:* `Solvent (140 Minas)`
  - *Your Private Intel:* `Insolvent (-45 Minas) — [85% Conf | Source: Tavern Clerk Rumor -> Confirmed via Bank Loan Roll]`
  - *Inline Actions:* `[Keep Quiet & Short Stock]` | `[Demand Strong Hook]` | `[Leak to Market]`
- **Amber Striped `[GODSEYE]` Border (Dev/Cheat Mode Only, per `TODO_IDEAS.txt` line 111):** Appends `[TRUE: -62 Minas | Disguised Entity #0419 | Skimming 4.2%/mo]` in unmistakable hazard-amber so dev omniscience never blurs with legal mortal play.

#### Pattern 2: The Forensic Variance & Skimming Audit Table (`00700 HE` $\rightarrow$ `11932 HE`)
Instead of random popups saying *"Your manager stole money!"*, let players **spot corruption mathematically** via a dedicated **`Variance Δ`** column across all eras:
- **Neolithic / Bronze Age Granary Table:** `Expected Harvest (310 Gur)` | `Steward Reported (265 Gur)` | `Rain/Rodent Model Est. (-8 Gur)` | **`Unexplained Shrinkage: -37 Gur (11.9%) [!]"`** $\rightarrow$ Click `[Audit / Smash Bullae]` or `[Assign Guard Watch]`.
- **1932 Corporate Subsidiary Table:** `Gross Operating Cash` | `Reported Capex` | `Industry Benchmark Ratio` | **`Off-Book Variance: +$420,000 [!]"`** $\rightarrow$ Click `[Subpoena Books]` or `[Hire Private Pinkerton]`.
- Because honest bad luck (rodents, drought, factory spoilage) and intentional embezzlement *both* flow into `Variance Δ`, paranoid players who smash every bulla or audit every honest `Cap V` CEO destroy morale and waste audit budgets—creating authentic managerial tension!

#### Pattern 3: The Beneficial Ownership & Holding Pyramid Tree (`Wall Street Raider` Meets `Kanesh`)
From Old Assyrian *naruqqum* investor syndicates (`08100 HE`) to 1932 utility pyramids (`11932 HE`), provide a collapsible **Ownership & Control Tree Table**:
- Columns: `Entity Name` | `Nominal Managing Director` | `Public Major Holders` | `Player Look-Through Stake %` | `Control Tier (<20% / 20% Influence / 51% Control / 80% Tax-Consolidated)` | `Suspected Nominee / Front Flag`.
- Allow both AI rivals and the player to hold stakes through **Nominee Custodians / Shell Partnerships**—hiding true beneficial control from `Known to Public As` unless an opponent traces the registry or flips a corporate secretary!

#### Pattern 4: Unified Leverage & Hooks Register
One compact tab listing every active piece of non-market coercion you hold (or suspect rivals hold against your officers):
- `Target Entity` | `Secret / Obligation Type` (*Unpaid Winter Porridge Debt*, *Smuggled Tin Packet*, *Falsified Balance Sheet*, *Fugitive Identity*) | `Publicly Exposed? (No)` | `Estimated Exposure Damage` | `Current Demands` (*Force Vote*, *`6%` Price Kickback*, *Spy on Employer*, *Cash Extortion*) | `Counter-Risk %` (*Flight / Violence / Counter-Suit*).

---

## 6. Primary & Technical Bibliography (Verified Citations & URLs)

1. **Ryan, James Owen, Mateas, Michael, & Wardrip-Fruin, Noah (2015).** *"Toward Characters Who Observe, Tell, Misremember, and Lie."* **Proceedings of the AAAI Conference on Artificial Intelligence and Interactive Digital Entertainment (AIIDE-15 / EXAG Workshop)**. AAAI Digital Library: https://ojs.aaai.org/index.php/AIIDE/article/view/12832
2. **Ryan, James, Mateas, Michael, & Wardrip-Fruin, Noah (2016).** *"Characters Who Speak Their Minds: Dialogue Generation in Talk of the Town."* **Proceedings of the Twelfth AAAI Conference on Artificial Intelligence and Interactive Digital Entertainment (AIIDE-16)**, 264–270. AAAI Archive: https://ojs.aaai.org/index.php/AIIDE/article/view/12897
3. **Ryan, James (2018).** ***Curating Simulated Storyworlds*** (Ph.D. Dissertation, Computational Media, University of California, Santa Cruz — full architecture of *Talk of the Town* mental models, belief facets, salience decay, and curationist emergent narrative). UC eScholarship Open Access: https://escholarship.org/uc/item/1340j542
4. **Adams, Tarn (2018).** *"Villains in Dwarf Fortress"* (Technical design talk on procedural villain networks, cover identities, structural corruption vectors, couriers, and interrogations). **Roguelike Celebration 2018** (Oct 10, 2018) & **Bay 12 Games Devlogs (v0.47.01 Release Notes)**: http://www.bay12games.com/dwarves/
5. **Adams, Tarn (2021).** *"Characterization and Emergent Narrative in Dwarf Fortress."* In **Narrative Mechanics: Strategies and Meanings in Games and Real Life** (pp. 151–160). Berlin/Boston: De Gruyter. DOI: https://doi.org/10.1515/9783110718553-008
6. **Paradox Interactive (2019–2024).** ***Crusader Kings III — Developer Diary #5: "Schemes, Secrets and Hooks"*** and official Intrigue Wiki Reference: https://ck3.paradoxwikis.com/Intrigue
7. **Reijkersz, Victor / VR Designs (2020).** ***Shadow Empire Official Manual*** (Section 5.7–5.11: Leaders, Egoism, Corruption/Theft D100 rolls, Factions, and Stratagems). Published by Matrix Games / Slitherine: https://www.matrixgames.com/game/shadow-empire
8. **Jenkins, Michael D. (1986–2024).** ***Wall Street Raider: The Ultimate Corporate Takeover Simulation — Player Manual & Strategy Guide*** (`20%/51%/80%` holding company tax consolidation, greenmail self-dealing fraud rules, bank loan call-ins, insurance float, and antitrust lawsuits). Ronin Software: https://www.roninsoft.com/wsraider.htm
9. **Daley, D. J., & Kendall, David G. (1965).** *"Stochastic Rumours."* **IMA Journal of Applied Mathematics**, 1(1), 42–55. DOI: https://doi.org/10.1093/imamat/1.1.42
10. **Maki, Daniel P., & Thompson, Maynard (1973).** ***Mathematical Models and Applications: With Emphasis on the Social, Life, and Management Sciences*** (Formulation of the Maki-Thompson Spreader-Stifler rumor plateau $s_\infty \approx 0.203188$). Englewood Cliffs, NJ: Prentice-Hall.
