// ============================================================================
// CAPITALIST 03 — Track 02 Blue Sky R&D
// sim_epistemic_society_cli.cpp
//
// Native C++20 Test Suite, 10-Year (3,650-Day) Emergent Town Simulator (N=250+
// Individuals, Firms, Banks & Parish Court starting 30/01/11932 HE), Side-by-Side
// Legal Mortal Player vs. [GODSEYE OMNISCIENCE] ASCII Tables, and Hardware
// Throughput Benchmark (100,000 Daily Social Encounters on AVX2).
//
// Compile (MSVC x64 C++20 AVX2):
//   cl /nologo /O2 /arch:AVX2 /std:c++20 /EHsc sim_epistemic_society_cli.cpp /Fe:sim_epistemic_society_cli.exe
// ============================================================================

#include "EpistemicSocialEngine.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

using namespace capitalist::epistemic;

namespace
{
    // Dual output stream writing simultaneously to stdout and simulation_chronicle_and_benchmarks.txt
    class TeePrinter
    {
    public:
        std::ostringstream buffer;

        template <typename T>
        TeePrinter& operator<<(const T& val)
        {
            std::cout << val;
            buffer << val;
            return *this;
        }

        void flush_to_file(const std::string& path) const
        {
            std::ofstream ofs(path, std::ios::binary);
            if (ofs)
            {
                const std::string content = buffer.str();
                ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
            }
        }
    };

    struct TestRegistry
    {
        int passed = 0;
        int failed = 0;

        void check(bool condition, const char* id, const std::string& desc, TeePrinter& out)
        {
            if (condition)
            {
                ++passed;
                out << "  [PASS] " << id << " | " << desc << "\n";
            }
            else
            {
                ++failed;
                out << "  [FAIL] " << id << " | " << desc << "\n";
            }
        }
    };

    // Mock structs matching Project/src/simulation/SimulationTypes.h & Calendar.h
    // to prove zero-dependency C++20 structural concept interoperability!
    struct MockProjectEntityId
    {
        std::uint64_t slot       = 0;
        std::uint64_t generation = 0;
    };

    struct MockProjectCalendarDate
    {
        std::int64_t unix_time = 0;
    };

    std::string pad_right(std::string s, std::size_t width)
    {
        if (s.size() > width)
        {
            return (width >= 3) ? (s.substr(0, width - 2) + "..") : s.substr(0, width);
        }
        s.append(width - s.size(), ' ');
        return s;
    }

    std::string pad_left(std::string s, std::size_t width)
    {
        if (s.size() > width) return s.substr(0, width);
        return std::string(width - s.size(), ' ') + s;
    }

    std::string fmt_float(float v, int prec = 2)
    {
        char buf[32]{};
        std::snprintf(buf, sizeof(buf), "%.*f", prec, static_cast<double>(v));
        return std::string(buf);
    }

    // ========================================================================
    // PART 1: RIGOROUS AUTOMATED UNIT & INVARIANT TEST SUITE (46 ASSERTIONS)
    // ========================================================================
    int run_unit_and_invariant_tests(TeePrinter& out)
    {
        TestRegistry reg;
        out << "====================================================================================================\n";
        out << " PART 1: AUTOMATED UNIT & INVARIANT VERIFICATION SUITE (THREE-TIER EPISTEMICS & 0-CENT CONSERVATION)\n";
        out << "====================================================================================================\n";

        // --- A. Hunix Calendar, Money Formatting & Structural Interop ---
        {
            const HunixDate start = HunixDate::from_civil_holocene(30, 1, 11932);
            reg.check(start.format_holocene('/') == "30/01/11932",
                "T01", "Holocene date 30/01/11932 HE formats identically to Calendar.h ('30/01/11932')", out);
            reg.check(start.to_hunix_seconds() > 0 &&
                      HunixDate::from_hunix_seconds(start.to_hunix_seconds()).unix_time == start.unix_time,
                "T02", "Hunix epoch offset (377,705,116,800s) round-trips without loss", out);

            const HunixDate neolithic = HunixDate::from_civil_holocene(30, 1, 25);
            reg.check(neolithic.format_holocene('/') == "30/01/00025" && neolithic.to_hunix_seconds() > 0,
                "T03", "Neolithic start date 30/01/00025 HE stays positive in Hunix atomic seconds", out);

            MockProjectEntityId proj_id{ 42ULL, 7ULL };
            EntityHandle eh = proj_id;
            MockProjectEntityId round_id = eh;
            MockProjectCalendarDate proj_cal{ start.unix_time };
            HunixDate hd = proj_cal;
            reg.check(round_id.slot == 42ULL && round_id.generation == 7ULL && hd.get_holocene_year() == 11932,
                "T04", "Zero-dependency C++20 structural concept bridge interoperates with SimulationTypes.h & Calendar.h", out);

            reg.check(format_money_cents(123456LL) == "$1,234.56" && format_money_cents(-503LL) == "-$5.03",
                "T05", "Exact int64_t cent formatter preserves cent precision across positive and negative values", out);
        }

        // --- B. Initial 3-Tier Knowledge Sync & Zero-Extra-Memory Sparse Fallback ---
        {
            EpistemicSocialWorld w(0x1111222233334444ULL);
            for (int i = 0; i < 32; ++i)
            {
                w.spawn_actor(SocialActorKind::Individual, "Citizen_" + std::to_string(i),
                    (i % 2 == 0) ? BiologicalSex::Male : BiologicalSex::Female, 28, 0.80f, 50000LL);
            }
            w.bind_mortal_player(0);

            reg.check(w.vault.size() == 0 && w.vault.approximate_heap_bytes() == 0,
                "T06", "At game start, SparseEpistemicVault allocates 0 records (0 extra memory for KnownToPlayer)", out);

            bool all_synced = true;
            for (std::uint32_t s = 0; s < 32; ++s)
            {
                const auto pub = w.query_character_view(s, EpistemicTier::KnownToPublic);
                const auto ply = w.query_character_view(s, EpistemicTier::KnownToPlayer);
                if (pub.display_name != ply.display_name ||
                    pub.perceived_sex != ply.perceived_sex ||
                    pub.perceived_post_op != ply.perceived_post_op ||
                    pub.perceived_cash_cents != ply.perceived_cash_cents ||
                    pub.perceived_debt_cents != ply.perceived_debt_cents)
                {
                    all_synced = false;
                }
            }
            reg.check(all_synced,
                "T07", "At game start, KnownToPlayer and KnownToPublic are 100% identical across all entities", out);
            reg.check(w.watermark.is_pure_legal_mortal_run(),
                "T08", "Querying KnownToPublic and KnownToPlayer leaves Legal Mortal watermark 100% untainted", out);

            // Create 3-tier divergence: Target #5 cooks ledger (+$9,000 fake cash); Player #0 audits #5 privately!
            w.attempt_cook_ledger(5, 900000LL);
            w.vault.upsert_belief(EpistemicBeliefRecord{
                .observer_slot       = 0,
                .subject_slot        = 5,
                .subject_persona_id  = w.actors.public_persona_ids[5],
                .fact_kind           = FactKind::TrueMeasuredCashCents,
                .source_kind         = SourceKind::ForensicLedgerAudit,
                .documented_proof    = 1u,
                .actionable_leverage = 1u,
                .confidence          = 0.99f,
                .claimed_value       = w.actors.factual_cash_cents[5],
                .hunix_timestamp_sec = w.current_date.to_hunix_seconds()
            });

            const auto pub5 = w.query_character_view(5, EpistemicTier::KnownToPublic);
            const auto ply5 = w.query_character_view(5, EpistemicTier::KnownToPlayer);
            const auto pub6 = w.query_character_view(6, EpistemicTier::KnownToPublic);
            const auto ply6 = w.query_character_view(6, EpistemicTier::KnownToPlayer);

            reg.check(pub5.perceived_cash_cents == 950000LL && ply5.perceived_cash_cents == 50000LL &&
                      ply5.known_ledger_falsified && ply5.known_ledger_gap_cents == 900000LL,
                "T09", "3-Tier Divergence: Public believes $9,500.00 cooked ledger while Player knows true $500.00", out);
            reg.check(pub6.perceived_cash_cents == ply6.perceived_cash_cents && !ply6.known_ledger_falsified,
                "T10", "Sparse isolation: Player override on Entity #5 does not bleed into Entity #6", out);

            // Now Peek via Factual_GODSEYE and verify watermark taint
            const auto god5 = w.query_character_view(5, EpistemicTier::Factual_GODSEYE);
            reg.check(god5.perceived_cash_cents == 50000LL && god5.has_godseye_badge &&
                      !w.watermark.is_pure_legal_mortal_run() && w.watermark.godseye_queries_issued == 1,
                "T11", "Querying Factual_GODSEYE returns ground truth with badge and watermarks session", out);
        }

        // --- C. Character Biology, Era-Gated Surgical Transition, Sterility & Marriage Law ---
        {
            EpistemicSocialWorld w(0x5555666677778888ULL);
            w.law.era_surgical_tech_unlocked = false; // Pre-modern 11932 HE

            const std::uint32_t m1 = w.spawn_actor(SocialActorKind::Individual, "Arthur", BiologicalSex::Male,   29, 0.88f, 10000LL);
            const std::uint32_t f1 = w.spawn_actor(SocialActorKind::Individual, "Beatrice", BiologicalSex::Female, 26, 0.84f, 10000LL);
            const std::uint32_t m2 = w.spawn_actor(SocialActorKind::Individual, "Conrad", BiologicalSex::Male,   31, 0.90f, 10000LL);
            const std::uint32_t m_sterile = w.spawn_actor(SocialActorKind::Individual, "Dorian", BiologicalSex::Male, 34, 0.0f, 10000LL);

            reg.check(!w.apply_post_op_transition(m1, true) &&
                      w.actors.factual_post_op_transition[m1] == 0 &&
                      std::abs(w.get_effective_fertility(m1) - 0.88f) < 1e-5f,
                "T12", "Era Gate: Post-op surgical transition is strictly rejected when era_surgical_tech_unlocked == false", out);

            // Unlock modern surgical tech (~12020+ HE)
            w.law.era_surgical_tech_unlocked = true;
            reg.check(w.apply_post_op_transition(m2, true, true) &&
                      w.actors.factual_post_op_transition[m2] == 1 &&
                      w.actors.factual_fertility_index[m2] == 0.0f &&
                      w.get_effective_fertility(m2) == 0.0f,
                "T13", "Post-Op Sterility Invariant: Enabling post_op_transition forces fertility_index == 0.0f (Sterile)", out);

            reg.check(w.can_biologically_reproduce(m1, f1),
                "T14", "Biological Reproduction: Fertile Male + Fertile Female -> eligible (true)", out);
            reg.check(!w.can_biologically_reproduce(m1, m2) &&
                      !w.can_biologically_reproduce(m2, f1) &&
                      !w.can_biologically_reproduce(m_sterile, f1),
                "T15", "Biological Reproduction: Post-Op + Male, Post-Op + Female, and Sterile + Female all return false", out);

            // Editor round-trip backup fertility restoration (matches CharacterEditor.gd _set_post_op(false))
            w.apply_post_op_transition(m2, false);
            reg.check(w.actors.factual_post_op_transition[m2] == 0 &&
                      std::abs(w.get_effective_fertility(m2) - 0.90f) < 1e-5f,
                "T16", "CharacterEditor Parity: Toggling post_op off in editor restores non-post-op backup fertility (0.90)", out);
            w.apply_post_op_transition(m2, true, true); // Re-enable post-op (Bio Male -> Post-Op Female)

            // Jurisdiction Marriage Law permutations
            w.law.allow_same_sex_marriage = false;
            w.law.sex_verification_basis  = SexVerificationBasis::StrictBirthBiological;
            reg.check(!w.can_legally_marry(m1, m2) && w.can_legally_marry(m1, f1),
                "T17", "JurisdictionMarriageLaw (StrictBirthBiological, no same-sex): Post-Op Female (Bio Male) + Bio Male disallowed", out);

            w.law.sex_verification_basis = SexVerificationBasis::LegalPapersAndPostOp;
            const bool legal_papers_ok   = w.can_legally_marry(m1, m2);

            // Cross-dressed disguise marriage under PresentedPublicPersona
            w.law.sex_verification_basis = SexVerificationBasis::PresentedPublicPersona;
            w.actors.public_presented_sex[m_sterile] = BiologicalSex::Female; // Cross-dressed presentation in pre-modern parish!
            const bool disguised_parish_ok = w.can_legally_marry(m1, m_sterile);

            w.law.sex_verification_basis  = SexVerificationBasis::StrictBirthBiological;
            w.law.allow_same_sex_marriage = true;
            const bool same_sex_modern_ok = w.can_legally_marry(m1, m_sterile);

            reg.check(legal_papers_ok && disguised_parish_ok && same_sex_modern_ok,
                "T18", "JurisdictionMarriageLaw: LegalPapersAndPostOp, PresentedPublicPersona disguise, and Same-Sex laws all evaluate accurately", out);
        }

        // --- D. Lorelei 14-Digit FaceCode, 12-Digit AppearanceCode & Bayesian Recognition ---
        {
            const FaceCode f_decoded = FaceCode::decode("03-08-19-11-05-24-01");
            reg.check(f_decoded.encode() == "03081911052401" &&
                      f_decoded.head == 3 && f_decoded.skin == 8 && f_decoded.eyes == 19 && f_decoded.freckles == 1,
                "T19", "14-Digit Lorelei FaceCode encodes/decodes all 7 pairs losslessly", out);

            const FaceCode f_clamped = FaceCode::decode("99999999999999");
            reg.check(f_clamped.encode() == "04122413062701",
                "T20", "FaceCode clamps out-of-range pairs to exact lorelei_parts.json catalog maximums (04,12,24,13,06,27,01)", out);

            const AppearanceCode a_decoded = AppearanceCode::decode("37-09-02-04-03-08");
            const AppearanceCode a_clamped = AppearanceCode::decode("999999999999");
            reg.check(a_decoded.encode() == "370902040308" && a_clamped.encode() == "481202050310",
                "T21", "12-Digit Lorelei AppearanceCode encodes/decodes 6 pairs & clamps to exact catalog bounds (48,12,02,05,03,10)", out);

            SimRng rng(0xABCD1234ULL);
            bool female_never_bearded = true;
            for (int i = 0; i < 200; ++i)
            {
                const AppearanceCode af  = AppearanceCode::randomize(rng, BiologicalSex::Female, false, false);
                const AppearanceCode apo = AppearanceCode::randomize(rng, BiologicalSex::Male,   true,  false);
                if (af.beard != 0 || apo.beard != 0) female_never_bearded = false;
            }
            reg.check(female_never_bearded,
                "T22", "Sex-aware default randomizer: Biological & Post-Op females never roll beards when free_style == false", out);

            const FaceCode fa = FaceCode::decode("02031407041000");
            const FaceCode fb = FaceCode::decode("04110212012501");
            reg.check(std::abs(face_similarity(fa, fa) - 1.0f) < 1e-6f &&
                      std::abs(face_similarity(fa, fb) - face_similarity(fb, fa)) < 1e-6f &&
                      face_similarity(fa, fb) < 0.30f,
                "T23", "Biometric face_similarity: self == 1.00, symmetric, and distant faces score < 0.30", out);

            // Family genetics similarity vs random strangers
            float child_sim_sum = 0.0f;
            float rand_sim_sum  = 0.0f;
            for (int i = 0; i < 200; ++i)
            {
                const FaceCode dad   = FaceCode::randomize(rng);
                const FaceCode mom   = FaceCode::randomize(rng);
                const FaceCode child = FaceCode::inherit_from_parents(dad, mom, rng);
                const FaceCode other = FaceCode::randomize(rng);
                child_sim_sum += 0.5f * (face_similarity(dad, child) + face_similarity(mom, child));
                rand_sim_sum  += face_similarity(dad, other);
            }
            reg.check((child_sim_sum / 200.0f) > (rand_sim_sum / 200.0f) + 0.25f,
                "T24", "Mendelian FaceCode inheritance produces > +0.25 higher craniofacial similarity than unrelated strangers", out);

            // Disguise mask properties
            const AppearanceCode app_base = AppearanceCode::decode("120201000002"); // Dark hair, bearded, no glasses
            AppearanceCode app_bg_only    = app_base;
            app_bg_only.backdrop          = 9;
            BiologicalSex new_pres        = BiologicalSex::Male;
            const AppearanceCode app_heavy = AppearanceCode::craft_disguise(app_base, BiologicalSex::Male, new_pres, true, rng);
            const float m_zero  = appearance_disguise_mask(app_base, app_base, BiologicalSex::Male, BiologicalSex::Male);
            const float m_bg    = appearance_disguise_mask(app_base, app_bg_only, BiologicalSex::Male, BiologicalSex::Male);
            const float m_heavy = appearance_disguise_mask(app_base, app_heavy, BiologicalSex::Male, new_pres);

            reg.check(m_zero == 0.0f && m_bg == 0.0f && m_heavy >= 0.65f && m_heavy <= 0.88f,
                "T25", "Disguise mask: identical=0.00, backdrop-only=0.00, full beard/hair/glasses/cross-dress disguise in [0.65, 0.88]", out);

            // Bayesian multi-encounter recognition vs stranger rejection
            float log_odds_fugitive = prob_to_log_odds(0.005f);
            const auto glance1 = evaluate_bayesian_recognition(log_odds_fugitive, fa, fa, m_heavy,
                BayesianEncounterParams{ .distance_lots = 14.0f, .observer_acuity = 0.65f, .familiarity = 0.85f, .interaction_minutes = 1.0f });
            log_odds_fugitive = glance1.posterior_log_odds;
            const bool survived_distant_glance = (glance1.posterior_probability < 0.02f);

            for (int enc = 0; enc < 12; ++enc)
            {
                const auto close_enc = evaluate_bayesian_recognition(log_odds_fugitive, fa, fa, m_heavy,
                    BayesianEncounterParams{ .distance_lots = 0.5f, .observer_acuity = 0.85f, .familiarity = 0.90f, .interaction_minutes = 15.0f });
                log_odds_fugitive = close_enc.posterior_log_odds;
            }
            const float final_fugitive_p = log_odds_to_prob(log_odds_fugitive);

            float log_odds_innocent = prob_to_log_odds(0.10f);
            for (int enc = 0; enc < 3; ++enc)
            {
                const auto clear_enc = evaluate_bayesian_recognition(log_odds_innocent, fb, fa, 0.0f,
                    BayesianEncounterParams{ .distance_lots = 1.0f, .observer_acuity = 0.80f, .familiarity = 0.90f, .interaction_minutes = 10.0f });
                log_odds_innocent = clear_enc.posterior_log_odds;
            }
            const float final_innocent_p = log_odds_to_prob(log_odds_innocent);

            const auto zero_fam_enc = evaluate_bayesian_recognition(prob_to_log_odds(0.005f), fa, fa, 0.0f,
                BayesianEncounterParams{ .distance_lots = 0.5f, .observer_acuity = 0.95f, .familiarity = 0.0f, .interaction_minutes = 30.0f });

            reg.check(survived_distant_glance && final_fugitive_p > 0.95f &&
                      final_innocent_p < 0.002f && std::abs(zero_fam_enc.log_likelihood_ratio) < 1e-7f,
                "T26", "Bayesian Recognition: survives distant glance, pierces disguise on close repeat scrutiny (>95%), clears strangers (<0.2%)", out);
        }

        // --- E. Financial Epistemics, Blackmail Hush Money & Debt-Dodge Clawback (0-Cent Conservation) ---
        {
            EpistemicSocialWorld w(0x9999AAAABBBBCCCCULL);
            w.civic_treasury_slot     = w.spawn_actor(SocialActorKind::CivicTreasury, "Parish Court Escrow", BiologicalSex::Male, 0, 0.0f, 500000LL);
            const std::uint32_t bank  = w.spawn_actor(SocialActorKind::Bank, "Aurelia Merchant Bank", BiologicalSex::Male, 0, 0.0f, 10000000LL);
            const std::uint32_t tycoon= w.spawn_actor(SocialActorKind::Individual, "Victor Sterling", BiologicalSex::Male, 41, 0.75f, 400000LL);
            const std::uint32_t fixer = w.spawn_actor(SocialActorKind::Individual, " Silas Vane",     BiologicalSex::Male, 36, 0.80f, 50000LL);
            const std::uint32_t saint = w.spawn_actor(SocialActorKind::Individual, "Clara Thorne",    BiologicalSex::Female, 33, 0.82f, 60000LL);

            const std::int64_t m0 = w.genesis_money_supply_cents;
            reg.check(m0 == 11010000LL && w.verify_zero_cent_conservation(),
                "T27", "Genesis closed monetary base M0 = $110,100.00 (11,010,000 exact cents)", out);

            // Bank issues $12,000.00 loan to Victor Sterling
            const std::uint32_t cid = w.issue_loan_double_entry(bank, tycoon, 1200000LL, 800);
            reg.check(cid == 1u && w.actors.factual_cash_cents[tycoon] == 1600000LL &&
                      w.actors.factual_cash_cents[bank] == 8800000LL && w.verify_zero_cent_conservation(),
                "T28", "Double-entry loan disbursement shifts exact cents Bank -> Borrower with 0-cent drift", out);

            // Victor cooks books by +$25,000.00
            w.attempt_cook_ledger(tycoon, 2500000LL);
            reg.check(w.compute_epistemic_wealth_illusion_gap_cents() == 2500000LL && w.verify_zero_cent_conservation(),
                "T29", "Cooking books creates exact +$25,000.00 Macroeconomic Epistemic Illusion Gap without creating factual cash", out);

            // Greedy low-honesty Fixer discovers cooked books and extorts hush money!
            w.actors.trait_greed[fixer]    = 0.94f;
            w.actors.trait_honesty[fixer]  = 0.05f;
            w.actors.trait_audacity[fixer] = 0.85f;
            w.actors.trait_paranoia[fixer] = 0.15f;

            w.actors.trait_paranoia[tycoon]= 0.88f;
            w.actors.trait_audacity[tycoon]= 0.20f;

            w.vault.upsert_belief(EpistemicBeliefRecord{
                .observer_slot       = fixer,
                .subject_slot        = tycoon,
                .subject_persona_id  = w.actors.public_persona_ids[tycoon],
                .fact_kind           = FactKind::TrueMeasuredCashCents,
                .source_kind         = SourceKind::ForensicLedgerAudit,
                .documented_proof    = 1u,
                .actionable_leverage = 1u,
                .confidence          = 0.98f,
                .claimed_value       = w.actors.factual_cash_cents[tycoon],
                .hunix_timestamp_sec = w.current_date.to_hunix_seconds()
            });

            const std::int64_t fixer_before  = w.actors.factual_cash_cents[fixer];
            const std::int64_t tycoon_before = w.actors.factual_cash_cents[tycoon];
            const auto bm_outcome = w.evaluate_and_act_on_leverage(fixer, tycoon, FactKind::TrueMeasuredCashCents);
            const std::int64_t fixer_gain    = w.actors.factual_cash_cents[fixer] - fixer_before;
            const std::int64_t tycoon_loss   = tycoon_before - w.actors.factual_cash_cents[tycoon];

            reg.check(bm_outcome == EpistemicSocialWorld::LeverageActionOutcome::BlackmailPaid &&
                      fixer_gain > 0 && fixer_gain == tycoon_loss && w.verify_zero_cent_conservation(),
                "T30", "Blackmail Hush Money: Greedy low-honesty NPC extorts exact int64_t cents settled via 0-sum double-entry", out);

            // Victor now flees & assumes cross-dressed disguise alias ' Madame Vesper ' to dodge the $12,000 bank debt!
            const std::uint32_t old_pid = w.actors.public_persona_ids[tycoon];
            const bool fled = w.execute_debt_dodge_disguise(tycoon, "Madame Vesper", true);
            const auto pub_vesper = w.query_non_godseye_view(tycoon, EpistemicTier::KnownToPublic, saint);

            reg.check(fled && w.actors.public_persona_ids[tycoon] != old_pid &&
                      pub_vesper.display_name == "Madame Vesper" &&
                      pub_vesper.perceived_debt_cents == 0LL &&
                      w.compute_debt_for_tier(tycoon, EpistemicTier::Factual_GODSEYE, true) == 1200000LL &&
                      w.verify_zero_cent_conservation(),
                "T31", "Debt-Dodge Identity Reset: New public alias sheds $12,000.00 debt from KnownToPublic while Factual_GODSEYE retains it", out);

            // Fixer's old secret was tied to Victor's OLD persona -> Fixer does NOT automatically know Madame Vesper is Victor!
            const auto fixer_view_before_recog = w.query_non_godseye_view(tycoon, EpistemicTier::KnownToPlayer, fixer);
            reg.check(!fixer_view_before_recog.known_disguise_active && fixer_view_before_recog.perceived_debt_cents == 0LL,
                "T32", "Persona Firewall: Prior observer does not magically pierce new alias without biometric encounter recognition", out);

            // High-honesty, high-acuity Clara Thorne (familiar with Victor) encounters Madame Vesper repeatedly -> unmasks & whistleblows!
            w.actors.trait_honesty[saint] = 0.96f;
            w.actors.trait_acuity[saint]  = 0.92f;
            w.set_familiarity(saint, tycoon, 0.95f);

            for (int k = 0; k < 14; ++k)
            {
                w.run_encounter_between(saint, tycoon, 0.5f, 15.0f);
            }
            const auto saint_view = w.query_non_godseye_view(tycoon, EpistemicTier::KnownToPlayer, saint);
            reg.check(saint_view.known_disguise_active && saint_view.true_name_if_known == "Victor Sterling",
                "T33", "Encounter Unmasking: Acute acquaintance pierces cross-dressed disguise after repeated close encounters", out);

            const std::int64_t bank_before_claw  = w.actors.factual_cash_cents[bank];
            const std::int64_t saint_before_bnty = w.actors.factual_cash_cents[saint];
            const auto wb_outcome = w.evaluate_and_act_on_leverage(saint, tycoon, FactKind::TrueIdentitySlot);
            const auto pub_after  = w.query_non_godseye_view(tycoon, EpistemicTier::KnownToPublic, fixer);

            reg.check(wb_outcome == EpistemicSocialWorld::LeverageActionOutcome::WhistleblownDirectly &&
                      pub_after.display_name == "Victor Sterling" &&
                      pub_after.public_credit_rating_bp == 320,
                "T34", "Whistleblowing: High-honesty observer publicizes disguise, restoring birth identity & collapsing credit to 320", out);

            reg.check(w.actors.factual_cash_cents[bank] > bank_before_claw &&
                      w.actors.factual_cash_cents[saint] > saint_before_bnty &&
                      w.compute_total_world_cash_cents() == m0 &&
                      w.verify_zero_cent_conservation(),
                "T35", "Creditor Clawback & Bounty: Seized funds repay Bank + Whistleblower with exact 0-cent conservation", out);
        }

        // --- F. Mortal Locality, Heir Succession & Tamper-Evident Watermark Security ---
        {
            EpistemicSocialWorld w(0xDEAD10CCCAFE2026ULL);
            const std::uint32_t p_slot   = w.spawn_actor(SocialActorKind::Individual, "Mortal Planner", BiologicalSex::Male, 52, 0.70f, 250000LL, 0, 1, 10, 10);
            const std::uint32_t heir_slot= w.spawn_actor(SocialActorKind::Individual, "Young Heir",     BiologicalSex::Female, 22, 0.85f, 10000LL, 0, 1, 11, 10);
            const std::uint32_t near_npc = w.spawn_actor(SocialActorKind::Individual, "Local Merchant", BiologicalSex::Male, 38, 0.80f, 80000LL, 0, 1, 14, 12);
            const std::uint32_t far_npc  = w.spawn_actor(SocialActorKind::Individual, "Distant Viceroy",BiologicalSex::Male, 45, 0.75f, 900000LL, 0, 2, 50, 50);

            w.bind_mortal_player(p_slot, heir_slot, 15);
            w.attempt_cook_ledger(near_npc, 300000LL);
            w.attempt_cook_ledger(far_npc,  700000LL);
            w.actors.trait_acuity[p_slot] = 0.99f;

            reg.check(w.player_inspect_character(near_npc),
                "T36", "Mortal Locality: Player CAN directly inspect co-located NPC within 15-lot (150m) perception radius", out);
            reg.check(!w.player_inspect_character(far_npc),
                "T37", "Mortal Locality: Player CANNOT directly inspect NPC in distant CityTile #2 under LegalMortal mode", out);

            // Give Mortal Planner 1 documented secret (audit ledger) and 1 undocumented rumor
            w.vault.upsert_belief(EpistemicBeliefRecord{
                .observer_slot       = p_slot,
                .subject_slot        = near_npc,
                .subject_persona_id  = w.actors.public_persona_ids[near_npc],
                .fact_kind           = FactKind::TrueMeasuredCashCents,
                .source_kind         = SourceKind::ForensicLedgerAudit,
                .documented_proof    = 1u, // Written in estate ledger!
                .actionable_leverage = 1u,
                .confidence          = 0.99f,
                .claimed_value       = 80000LL,
                .hunix_timestamp_sec = w.current_date.to_hunix_seconds()
            });
            w.vault.upsert_belief(EpistemicBeliefRecord{
                .observer_slot       = p_slot,
                .subject_slot        = far_npc,
                .subject_persona_id  = w.actors.public_persona_ids[far_npc],
                .fact_kind           = FactKind::BiologicalSexFact,
                .source_kind         = SourceKind::InformantTip,
                .documented_proof    = 0u, // Unwritten personal memory!
                .actionable_leverage = 0u,
                .confidence          = 0.85f,
                .claimed_value       = 0LL,
                .hunix_timestamp_sec = w.current_date.to_hunix_seconds()
            });

            const bool died = w.trigger_lethal_hazard_on_player();
            reg.check(died && w.player.player_slot == heir_slot &&
                      w.player.succession_generation_count == 1 &&
                      w.actors.factual_cash_cents[heir_slot] == 260000LL &&
                      w.verify_zero_cent_conservation(),
                "T38", "Mortal Succession: Player death transfers agency + exact $2,500.00 estate to Heir with 0-cent drift", out);

            const bool heir_got_documented   = (w.vault.find_belief(heir_slot, near_npc, FactKind::TrueMeasuredCashCents) != nullptr);
            const bool heir_lost_unwritten   = (w.vault.find_belief(heir_slot, far_npc,  FactKind::BiologicalSexFact) == nullptr);
            reg.check(heir_got_documented && heir_lost_unwritten,
                "T39", "Epistemic Succession: Heir inherits documented dossier proof but loses deceased character's unwritten memories", out);
            reg.check(w.watermark.is_pure_legal_mortal_run(),
                "T40", "Legal Mortal Integrity: Full inspection + mortal death + heir succession remains a Pure Legal Mortal Run", out);

            // Toggle Superman_SolarMode ("powered by the sun")
            w.watermark.set_agency_mode(AgencyMode::Superman_SolarMode, w.current_date.to_hunix_seconds());
            const bool remote_ok   = w.player_inspect_character(far_npc);
            const bool died_solar  = w.trigger_lethal_hazard_on_player();
            reg.check(remote_ok && !died_solar &&
                      (w.watermark.taint_bitmask & WatermarkFlags::kTaint_SupermanActive) != 0 &&
                      (w.watermark.taint_bitmask & WatermarkFlags::kTaint_RemoteGlobalAct) != 0 &&
                      (w.watermark.taint_bitmask & WatermarkFlags::kTaint_DeathBypassed) != 0,
                "T41", "Superman Solar Mode: Enables global remote inspection & immortality while recording exact taint bitflags", out);

            // Switch back to LegalMortal -> run must STILL be watermarked as tainted!
            w.watermark.set_agency_mode(AgencyMode::LegalMortal, w.current_date.to_hunix_seconds());
            reg.check(!w.watermark.is_pure_legal_mortal_run() && !w.watermark.is_tampered(),
                "T42", "Permanent Watermark: Reverting from Superman/GODSEYE back to LegalMortal never erases historical taint", out);

            // Simulate malicious save-file editing: zeroing taint_bitmask and counters without valid genesis hash chain!
            SessionIntegrityWatermark forged = w.watermark;
            forged.taint_bitmask          = 0;
            forged.shadow_event_counter   = 0;
            forged.godseye_active_ticks   = 0;
            forged.godseye_queries_issued = 0;
            forged.superman_active_ticks  = 0;
            forged.superman_interventions = 0;
            forged.first_taint_hunix_sec  = -1;
            reg.check(forged.is_tampered() && !forged.is_pure_legal_mortal_run(),
                "T43", "Tamper-Evident Chain Hash: Hex-editing taint_bitmask & counters to 0 is caught by rolling_chain_hash", out);

            // Also verify forging rolling_chain_hash while leaving a counter non-zero is caught
            SessionIntegrityWatermark forged2 = w.watermark;
            forged2.taint_bitmask      = 0;
            forged2.rolling_chain_hash = forged2.expected_clean_genesis_hash();
            reg.check(forged2.is_tampered() && !forged2.is_pure_legal_mortal_run(),
                "T44", "Tamper-Evident Cross-Check: Forging genesis hash without matching shadow counters is rejected", out);
        }

        out << "----------------------------------------------------------------------------------------------------\n";
        out << " UNIT & INVARIANT SUITE SUMMARY: " << reg.passed << " PASSED, " << reg.failed << " FAILED\n";
        out << "====================================================================================================\n\n";
        return reg.failed;
    }

    // ========================================================================
    // PART 2: 10-YEAR (3,650-DAY) EMERGENT TOWN SIMULATION (N = 250 + INSTITUTIONS)
    // ========================================================================
    void run_ten_year_emergent_town_simulation(TeePrinter& out)
    {
        out << "====================================================================================================\n";
        out << " PART 2: 10-YEAR (3,650-DAY) EMERGENT TOWN SIMULATION — PORT AURELIA (30/01/11932 -> 28/01/11942 HE)\n";
        out << "====================================================================================================\n";

        EpistemicSocialWorld world(0xCA917A1157DEC14ULL);
        world.current_date = HunixDate::from_civil_holocene(30, 1, 11932);

        // Configure Port Aurelia 11932 HE Parish Law (Pre-modern surgical tech, parish persona registry)
        world.law.jurisdiction_name            = "Port Aurelia Maritime Parish (11932 HE)";
        world.law.era_surgical_tech_unlocked   = false;
        world.law.sex_verification_basis       = SexVerificationBasis::PresentedPublicPersona;
        world.law.allow_same_sex_marriage      = false;
        world.law.annul_on_identity_fraud      = true;
        world.law.cultural_nonconformity_stigma= 0.68f;
        world.law.fraud_statutory_fine_cents   = 300000LL; // $3,000.00
        world.law.whistleblower_bounty_bp      = 1200;     // 12.00%

        static const std::array<const char*, 32> kFirstMale = {
            "Cassian", "Julian", "Victor", "Alistair", "Gideon", "Marcus", "Sebastian", "Lucian",
            "Edmund", "Arthur", "Henrik", "Dorian", "Thaddeus", "Benedict", "Conrad", "Felix",
            "damian", "Roderick", "percival", "Tobias", "Augustus", "Cyrus", "Leander", "Silas",
            "Quentin", "Oswald", "Marius", "Elias", "vincent", "Hugo", "Malachi", "Ambrose"
        };
        static const std::array<const char*, 32> kFirstFemale = {
            "Evelyn", "Clara", "Beatrice", "Helena", "Vivienne", "Rosalind", "Cordelia", "Miriam",
            "Genevieve", "Lydia", "Octavia", "Eleanor", "Sylvia", "Adelaide", "Celeste", "Florence",
            "Margot", "Camille", "Daphne", "Vera", "Isadora", "Seraphina", "Nora", " Louisa",
            "Penelope", "iris", "Matilda", "Constance", "Aurelia", "Valerie", "Lillian", "Estelle"
        };
        static const std::array<const char*, 36> kSurnames = {
            "Holt", "Sterling", "Vance", "Thorne", "Blackwood", "Mercer", "Ashford", "Kessler",
            "Vane", "Caldwell", "Fairchild", "Lockhart", "Pemberton", "Langley", "Garrison", "Hargreaves",
            "croft", "Sinclair", "Whitmore", "castellano", "Bellingham", "Waverly", "kingsley", "radcliffe",
            "Montague", "Aldridge", "falkner", "Prescott", "Hawthorne", "Delacroix", "Sutherland", "Marlowe",
            "Beaumont", "Cromwell", "Devereaux", "Stanton"
        };
        const std::vector<std::string> alias_pool = {
            "Peregrine Frost", "Madame Vesper", "Captain Rook", "Widow Mallory",
            "Signor Bellini", "Baroness Kestrel", "Ezekiel Cross", "Lady Nightingale",
            "Barnaby Finch", "Mademoiselle Loire", "Doctor Ash", "Cornelius Locke",
            "Sister Marigold", "Solomon Grey", "Countess Morozova", "Gaspard Noir"
        };

        auto proper_case = [](std::string s) {
            while (!s.empty() && s.front() == ' ') s.erase(s.begin());
            if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
            return s;
        };

        std::vector<std::uint32_t> individual_slots;
        std::vector<std::uint32_t> firm_slots;
        std::vector<std::uint32_t> bank_slots;
        individual_slots.reserve(280);

        // Slot 0: Mortal In-World Player Character (Inspector Cassian Holt)
        const std::uint32_t player_slot = world.spawn_actor(
            SocialActorKind::Individual, "Cassian Holt", BiologicalSex::Male, 34, 0.85f,
            450000LL, 0, 0, 30, 30);
        world.actors.trait_acuity[player_slot]  = 0.86f;
        world.actors.trait_honesty[player_slot] = 0.82f;
        individual_slots.push_back(player_slot);

        // Spawn remaining 249 Citizens (Total N = 250 Individuals!)
        for (int i = 1; i < 250; ++i)
        {
            const BiologicalSex sex = (world.rng.next_float() < 0.50f) ? BiologicalSex::Male : BiologicalSex::Female;
            const std::string first = proper_case((sex == BiologicalSex::Male)
                ? kFirstMale[static_cast<std::size_t>(i % kFirstMale.size())]
                : kFirstFemale[static_cast<std::size_t>(i % kFirstFemale.size())]);
            const std::string last  = proper_case(kSurnames[static_cast<std::size_t>((i * 7 + 3) % kSurnames.size())]);
            const std::string full_name = first + " " + last + " #" + std::to_string(i);

            const int age = world.rng.range_int(19, 58);
            const std::int64_t start_cash = static_cast<std::int64_t>(world.rng.range_int(600, 18000)) * 100LL;
            const std::uint32_t slot = world.spawn_actor(
                SocialActorKind::Individual, full_name, sex, age,
                world.rng.range_float(0.35f, 0.98f), start_cash,
                0, 0, world.rng.range_int(0, 60), world.rng.range_int(0, 60));
            individual_slots.push_back(slot);
        }

        // Spawn 16 Commercial Firms / Workshops
        for (int f = 0; f < 16; ++f)
        {
            const std::uint32_t f_slot = world.spawn_actor(
                SocialActorKind::CommercialFirm,
                proper_case(kSurnames[static_cast<std::size_t>(f)]) + " Trading Co.",
                BiologicalSex::Male, 10, 0.0f, 3500000LL, 0, 0, (f * 4) % 60, (f * 7) % 60);
            firm_slots.push_back(f_slot);
        }

        // Spawn 4 Merchant Banks
        static const char* kBankNames[4] = {
            "First Aurelia Bank", "Harbor Bullion Trust", "Continental Exchange Bank", "Crown & Anchor Savings"
        };
        for (int b = 0; b < 4; ++b)
        {
            const std::uint32_t b_slot = world.spawn_actor(
                SocialActorKind::Bank, kBankNames[b], BiologicalSex::Male, 25, 0.0f,
                25000000LL, 0, 0, 28 + b * 2, 28 + b * 2);
            world.actors.trait_acuity[b_slot]  = 0.84f;
            world.actors.trait_honesty[b_slot] = 0.90f;
            bank_slots.push_back(b_slot);
        }

        // Spawn 1 Civic Parish Court Treasury
        world.civic_treasury_slot = world.spawn_actor(
            SocialActorKind::CivicTreasury, "Port Aurelia Civil Treasury",
            BiologicalSex::Male, 100, 0.0f, 5000000LL, 0, 0, 30, 30);

        // Assign employers & initial town social familiarity web
        for (std::size_t i = 0; i < individual_slots.size(); ++i)
        {
            const std::uint32_t c_slot = individual_slots[i];
            world.actors.employer_slot[c_slot] = firm_slots[i % firm_slots.size()];
            for (int nb = 1; nb <= 6; ++nb)
            {
                const std::uint32_t peer = individual_slots[(i + static_cast<std::size_t>(nb * 13)) % individual_slots.size()];
                world.set_familiarity(c_slot, peer, world.rng.range_float(0.45f, 0.88f));
            }
        }

        world.bind_mortal_player(player_slot, individual_slots[1], 15);
        const std::string start_date_str = world.current_date.format_holocene('/');
        const std::int64_t genesis_m0    = world.genesis_money_supply_cents;

        // Track peak Macroeconomic Epistemic Illusion Gap over the decade
        std::int64_t peak_illusion_gap_cents = 0;
        std::string  peak_illusion_date;
        bool         every_single_day_conserved = true;

        const auto sim_t0 = std::chrono::high_resolution_clock::now();

        for (int day = 0; day < 3650; ++day)
        {
            const std::size_t prev_actor_count = world.actors.size();
            world.step_simulation_day(individual_slots, firm_slots, bank_slots, alias_pool);

            // Register any dynastic newborns into the town population vector
            for (std::size_t ns = prev_actor_count; ns < world.actors.size(); ++ns)
            {
                if (world.actors.actor_kinds[ns] == SocialActorKind::Individual)
                {
                    individual_slots.push_back(static_cast<std::uint32_t>(ns));
                }
            }

            if (!world.verify_zero_cent_conservation())
            {
                every_single_day_conserved = false;
            }

            const std::int64_t gap = world.compute_epistemic_wealth_illusion_gap_cents();
            if (std::abs(gap) > std::abs(peak_illusion_gap_cents))
            {
                peak_illusion_gap_cents = gap;
                peak_illusion_date      = world.current_date.format_holocene('/');
            }
        }

        const auto sim_t1 = std::chrono::high_resolution_clock::now();
        const double sim_ms = std::chrono::duration<double, std::milli>(sim_t1 - sim_t0).count();

        out << "  Simulation Span        : " << start_date_str << " HE  ->  " << world.current_date.format_holocene('/') << " HE (3,650 SI Days)\n";
        out << "  Population Final       : " << individual_slots.size() << " Citizens (250 Founders + "
            << world.total_children_born << " Dynastic Births), 16 Firms, 4 Banks, 1 Parish Court\n";
        out << "  Wall-Clock Sim Time    : " << fmt_float(static_cast<float>(sim_ms), 2) << " ms ("
            << fmt_float(static_cast<float>(3650.0 / (sim_ms / 1000.0)), 0) << " simulated days/sec)\n";
        out << "  Genesis Money Supply   : " << format_money_cents(genesis_m0) << " (" << genesis_m0 << " exact cents)\n";
        out << "  Final Money Supply     : " << format_money_cents(world.compute_total_world_cash_cents())
            << " (3,650-Day Conservation Verified = " << (every_single_day_conserved ? "TRUE [0-CENT DRIFT]" : "FALSE") << ")\n";
        out << "  Double-Entry Tx Count  : " << world.journal.size() << " balanced journal entries settled\n";
        out << "  Social Encounters      : " << world.total_encounters_processed << " Bayesian encounters evaluated\n";
        out << "  Emergent Tallies       : "
            << world.total_disguise_flights << " Debt-Dodge Disguise Flights | "
            << world.total_disguises_unmasked << " Fugitives Unmasked | "
            << world.total_blackmail_events << " Blackmails Paid (" << format_money_cents(world.total_blackmail_settled_cents) << ")\n";
        out << "                         : "
            << world.total_whistleblow_events << " Public Whistleblows | "
            << "Clawbacks Recovered: " << format_money_cents(world.total_clawback_recovered_cents) << " | "
            << "Bounties Paid: " << format_money_cents(world.total_whistleblower_bounties_cents) << "\n";
        out << "                         : "
            << world.total_marriages_formed << " Parish Marriages | "
            << world.total_children_born << " Dynastic Heirs Born\n";
        out << "  Peak Epistemic Bubble  : " << format_money_cents(peak_illusion_gap_cents)
            << " gap (Public Perceived Wealth minus Factual Wealth on " << peak_illusion_date << " HE)\n";
        out << "  Current End-Year Bubble: " << format_money_cents(world.compute_epistemic_wealth_illusion_gap_cents()) << "\n";

        // Memory Budget Proof: O(N) Base SoA + Sparse Belief Vault vs Naive Dense O(N^2)
        const std::size_t soa_bytes    = world.base_soa_bytes();
        const std::size_t sparse_bytes = world.vault.approximate_heap_bytes();
        const std::size_t dense_o_n2   = world.actors.size() * world.actors.size() * 8ULL * sizeof(EpistemicBeliefRecord);
        out << "  Memory Footprint       : Base SoA = " << (soa_bytes / 1024) << " KB + Sparse Vault ("
            << world.vault.size() << " beliefs) = " << (sparse_bytes / 1024) << " KB  [Total = "
            << ((soa_bytes + sparse_bytes) / 1024) << " KB vs Naive O(N^2) = "
            << (dense_o_n2 / (1024 * 1024)) << " MB -> "
            << fmt_float(static_cast<float>(dense_o_n2) / static_cast<float>(soa_bytes + sparse_bytes), 1) << "x smaller!]\n";
        out << "  Session Integrity      : " << world.watermark.describe_badge() << "\n\n";

        // --------------------------------------------------------------------
        // Select Showcase Subjects for Side-by-Side Legal Mortal vs [GODSEYE] Tables!
        // Prioritize: (1) Currently active disguised fugitives, (2) Active book-cookers,
        //             (3) Unmasked scandal survivors, (4) Mortal Player & top blackmailers!
        // --------------------------------------------------------------------
        std::vector<std::uint32_t> showcase_slots;
        showcase_slots.push_back(player_slot);

        for (std::uint32_t s : individual_slots)
        {
            if (s == player_slot) continue;
            if (world.actors.is_in_disguise[s] && showcase_slots.size() < 6)
            {
                showcase_slots.push_back(s);
            }
        }
        for (std::uint32_t s : individual_slots)
        {
            if (std::find(showcase_slots.begin(), showcase_slots.end(), s) != showcase_slots.end()) continue;
            if (world.actors.reported_cash_cents[s] != world.actors.factual_cash_cents[s] && showcase_slots.size() < 10)
            {
                showcase_slots.push_back(s);
            }
        }
        for (std::uint32_t s : individual_slots)
        {
            if (std::find(showcase_slots.begin(), showcase_slots.end(), s) != showcase_slots.end()) continue;
            if (world.actors.public_credit_rating_bp[s] <= 360 && showcase_slots.size() < 12)
            {
                showcase_slots.push_back(s);
            }
        }
        for (std::uint32_t s : bank_slots)
        {
            if (showcase_slots.size() < 14) showcase_slots.push_back(s);
        }

        // TABLE 1: LEGAL MORTAL PLAYER VIEW (KnownToPlayer, falling back cleanly to KnownToPublic — ZERO TAINT!)
        out << "----------------------------------------------------------------------------------------------------\n";
        out << " TABLE A: LEGAL MORTAL PLAYER VIEW (EpistemicTier::KnownToPlayer — Bounded In-World Perception)\n";
        out << " Watermark Before/After Legal Table Render: " << world.watermark.describe_badge() << "\n";
        out << "----------------------------------------------------------------------------------------------------\n";
        out << " " << pad_right("SLOT", 5)
            << " | " << pad_right("PERSONA", 7)
            << " | " << pad_right("PERCEIVED NAME / ALIAS", 24)
            << " | " << pad_right("SEX", 6)
            << " | " << pad_left("PERCEIVED CASH", 14)
            << " | " << pad_left("PERCEIVED DEBT", 14)
            << " | " << pad_left("CR", 4)
            << " | " << pad_right("PLAYER DOSSIER NOTE", 22) << "\n";
        out << "-------+---------+--------------------------+--------+----------------+----------------+------+------------------------\n";

        for (std::uint32_t s : showcase_slots)
        {
            const TieredCharacterView pv = world.query_character_view(s, EpistemicTier::KnownToPlayer);
            std::string note = "Public Consensus";
            if (s == player_slot) note = "[SELF: Mortal Player]";
            else if (pv.known_disguise_active) note = "PIERCED: " + pv.true_name_if_known;
            else if (pv.known_ledger_falsified) note = "AUDITED GAP: " + format_money_cents(pv.known_ledger_gap_cents);

            out << " " << pad_right("#" + std::to_string(s), 5)
                << " | " << pad_right("P" + std::to_string(pv.perceived_persona_id), 7)
                << " | " << pad_right(pv.display_name, 24)
                << " | " << pad_right(sex_to_cstr(pv.perceived_sex), 6)
                << " | " << pad_left(format_money_cents(pv.perceived_cash_cents), 14)
                << " | " << pad_left(format_money_cents(pv.perceived_debt_cents), 14)
                << " | " << pad_left(std::to_string(pv.public_credit_rating_bp), 4)
                << " | " << pad_right(note, 22) << "\n";
        }
        out << "\n";

        // TABLE 2: TOGGLE [GODSEYE OMNISCIENCE] ON — REVEALING RAW GROUND TRUTH & DISCREPANCIES!
        out << "----------------------------------------------------------------------------------------------------\n";
        out << " TABLE B: [GODSEYE OMNISCIENCE] DEV OVERLAY (EpistemicTier::Factual_GODSEYE — Raw RAM Ground Truth)\n";
        out << "----------------------------------------------------------------------------------------------------\n";
        out << " " << pad_right("SLOT", 5)
            << " | " << pad_right("TRUE BIRTH IDENTITY", 22)
            << " | " << pad_right("BIO/PRES", 8)
            << " | " << pad_left("MEASURED CASH", 14)
            << " | " << pad_left("TRUE FULL DEBT", 14)
            << " | " << pad_right("FACE (14) / APP (12)", 27)
            << " | " << pad_right("[GODSEYE] TRUTH DELTA", 24) << "\n";
        out << "-------+------------------------+----------+----------------+----------------+-----------------------------+-------------------------\n";

        for (std::uint32_t s : showcase_slots)
        {
            const TieredCharacterView gv = world.query_character_view(s, EpistemicTier::Factual_GODSEYE);
            const std::string bio_pres = std::string(gv.perceived_sex == BiologicalSex::Male ? "M" : "F") + "/" +
                std::string(world.actors.public_presented_sex[s] == BiologicalSex::Male ? "M" : "F") +
                (gv.perceived_post_op ? "*" : "");
            const std::string codes = gv.face_code.encode() + "/" + gv.appearance_code.encode();

            std::string delta_tag = "Honest / Synced";
            if (gv.known_disguise_active)
            {
                delta_tag = "[GODSEYE] DISGUISE<-P" + std::to_string(gv.known_prior_persona_id);
            }
            else if (gv.known_ledger_falsified)
            {
                delta_tag = "[GODSEYE] COOKED +" + format_money_cents(gv.known_ledger_gap_cents);
            }
            else if (world.actors.public_credit_rating_bp[s] <= 360)
            {
                delta_tag = "Unmasked & Clawed Back";
            }

            out << " " << pad_right("#" + std::to_string(s), 5)
                << " | " << pad_right(gv.true_name_if_known, 22)
                << " | " << pad_right(bio_pres, 8)
                << " | " << pad_left(format_money_cents(gv.perceived_cash_cents), 14)
                << " | " << pad_left(format_money_cents(gv.perceived_debt_cents), 14)
                << " | " << pad_right(codes, 27)
                << " | " << pad_right(delta_tag, 24) << "\n";
        }
        out << " Watermark After GODSEYE Inspection: " << world.watermark.describe_badge() << "\n\n";

        // --------------------------------------------------------------------
        // CHRONOLOGICAL CHRONICLE OF TOP EMERGENT DRAMAS (ZERO SCRIPTED DIALOGUES!)
        // --------------------------------------------------------------------
        out << "----------------------------------------------------------------------------------------------------\n";
        out << " CHRONOLOGICAL CHRONICLE OF TOP EMERGENT SOCIAL & FINANCIAL DRAMAS (11932 - 11942 HE)\n";
        out << "----------------------------------------------------------------------------------------------------\n";

        // Pick a rich representative cross-section (up to 26 dramatic highlights in chronological order)
        std::vector<const ChronicleEvent*> highlights;
        int c_flight = 0, c_pierce = 0, c_bm = 0, c_refuse = 0, c_unmask = 0, c_audit = 0, c_family = 0;
        for (const auto& ev : world.chronicle)
        {
            bool take = false;
            switch (ev.kind)
            {
                case EmergentDramaKind::DebtDodgeDisguiseFlight:  if (c_flight++ < 5) take = true; break;
                case EmergentDramaKind::DisguisePiercedPrivately: if (c_pierce++ < 4) take = true; break;
                case EmergentDramaKind::AuditUncoveredFraud:      if (c_audit++  < 3) take = true; break;
                case EmergentDramaKind::BlackmailExtortionPaid:   if (c_bm++     < 5) take = true; break;
                case EmergentDramaKind::BlackmailRefused:         if (c_refuse++ < 3) take = true; break;
                case EmergentDramaKind::PublicWhistleblowUnmask:  if (c_unmask++ < 6) take = true; break;
                case EmergentDramaKind::MarriageFormed:
                case EmergentDramaKind::MarriageAnnulledOnFraud:
                case EmergentDramaKind::DynastyChildBorn:         if (c_family++ < 4) take = true; break;
                default: break;
            }
            if (take) highlights.push_back(&ev);
        }

        for (const ChronicleEvent* ev : highlights)
        {
            out << "  [" << ev->holocene_date_str << " HE] PUBLIC  : " << ev->public_headline << "\n";
            out << "                   GODSEYE : " << ev->godseye_truth_note << "\n";
        }
        out << "\n";
    }

    // ========================================================================
    // PART 3: RYZEN 9 7940HS AVX2 THROUGHPUT & SCALING BENCHMARKS
    // ========================================================================
    void run_hardware_benchmarks(TeePrinter& out)
    {
        out << "====================================================================================================\n";
        out << " PART 3: RYZEN 9 7940HS AVX2 PERFORMANCE & O(N) SPARSE MEMORY SCALING BENCHMARKS\n";
        out << "====================================================================================================\n";

        // Benchmark 1: 100,000 Daily Social Encounters (Pure Biometric + Disguise Mask + Bayesian Posterior Kernel)
        {
            SimRng rng(0x7940BEEF2026ULL);
            constexpr std::size_t kPop = 1024;
            std::vector<FaceCode> faces(kPop);
            std::vector<AppearanceCode> old_apps(kPop);
            std::vector<AppearanceCode> cur_apps(kPop);
            std::vector<BiologicalSex> old_sex(kPop);
            std::vector<BiologicalSex> cur_sex(kPop);
            std::vector<float> acuity(kPop);
            std::vector<float> log_odds(kPop, -5.29f);

            for (std::size_t i = 0; i < kPop; ++i)
            {
                faces[i]    = FaceCode::randomize(rng);
                old_sex[i]  = (i & 1) ? BiologicalSex::Female : BiologicalSex::Male;
                old_apps[i] = AppearanceCode::randomize(rng, old_sex[i], false, false);
                cur_apps[i] = AppearanceCode::craft_disguise(old_apps[i], old_sex[i], cur_sex[i], (i % 3 == 0), rng);
                acuity[i]   = rng.range_float(0.35f, 0.98f);
            }

            constexpr int kEncounters = 100000;
            float checksum_acc = 0.0f;

            const auto t0 = std::chrono::high_resolution_clock::now();
            for (int e = 0; e < kEncounters; ++e)
            {
                const std::size_t obs = static_cast<std::size_t>(e) & (kPop - 1);
                const std::size_t tgt = static_cast<std::size_t>(e * 7 + 13) & (kPop - 1);
                const std::size_t mem = (e & 3) == 0 ? tgt : ((tgt + 1) & (kPop - 1));

                const float mask = appearance_disguise_mask(old_apps[tgt], cur_apps[tgt], old_sex[tgt], cur_sex[tgt]);
                const BayesianEncounterParams p{
                    .distance_lots       = static_cast<float>((e & 7) + 1),
                    .half_decay_lots     = 6.0f,
                    .observer_acuity     = acuity[obs],
                    .familiarity         = 0.80f,
                    .interaction_minutes = 6.0f
                };
                const auto upd = evaluate_bayesian_recognition(log_odds[tgt], faces[tgt], faces[mem], mask, p);
                log_odds[tgt]  = upd.posterior_log_odds;
                checksum_acc  += upd.posterior_probability;
            }
            const auto t1 = std::chrono::high_resolution_clock::now();
            const double elapsed_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
            const double m_enc_per_sec = (static_cast<double>(kEncounters) / (elapsed_ms / 1000.0)) / 1e6;

            out << "  [BENCH 1] 100,000 Biometric + Disguise + Bayesian Log-Odds Encounters (SoA Kernel):\n";
            out << "            Wall Time   : " << fmt_float(static_cast<float>(elapsed_ms), 3) << " ms\n";
            out << "            Throughput  : " << fmt_float(static_cast<float>(m_enc_per_sec), 2)
                << " Million encounters/sec (" << fmt_float(static_cast<float>(elapsed_ms * 10.0), 2) << " ns/encounter)\n";
            out << "            Anti-DCE Sum: " << fmt_float(checksum_acc, 2) << "\n\n";
        }

        // Benchmark 2: Full Engine 100,000 Stateful World Encounters on N = 10,000 Metropolitan Citizens!
        {
            EpistemicSocialWorld metro(0x10000C177ULL);
            constexpr int kMetroPop = 10000;
            for (int i = 0; i < kMetroPop; ++i)
            {
                const std::uint32_t s = metro.spawn_actor(
                    SocialActorKind::Individual,
                    "MetroCitizen_" + std::to_string(i),
                    (i & 1) ? BiologicalSex::Female : BiologicalSex::Male,
                    25 + (i % 35), 0.80f, 100000LL, 0, 0, i % 100, (i / 100) % 100);
                // Put 5% of city (500 fugitives!) into active disguises
                if (i % 20 == 0)
                {
                    metro.execute_debt_dodge_disguise(s, "MetroAlias_" + std::to_string(i), (i % 40 == 0));
                }
            }
            // Seed 20,000 acquaintance links
            for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(kMetroPop); ++i)
            {
                metro.set_familiarity(i, (i + 20u) % kMetroPop, 0.85f);
                metro.set_familiarity(i, (i + 40u) % kMetroPop, 0.75f);
            }

            constexpr int kFullWorldEncounters = 100000;
            const auto t0 = std::chrono::high_resolution_clock::now();
            for (int e = 0; e < kFullWorldEncounters; ++e)
            {
                const std::uint32_t obs = static_cast<std::uint32_t>(e % kMetroPop);
                const std::uint32_t tgt = static_cast<std::uint32_t>((obs + ((e & 1) ? 20u : 7u)) % kMetroPop);
                metro.run_encounter_between(obs, tgt, 1.5f, 8.0f);
            }
            const auto t1 = std::chrono::high_resolution_clock::now();
            const double elapsed_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
            const double m_enc_per_sec = (static_cast<double>(kFullWorldEncounters) / (elapsed_ms / 1000.0)) / 1e6;

            const std::size_t metro_soa_kb    = metro.base_soa_bytes() / 1024;
            const std::size_t metro_sparse_kb = metro.vault.approximate_heap_bytes() / 1024;
            const std::size_t naive_dense_mb  = (static_cast<std::size_t>(kMetroPop) * kMetroPop * 8ULL * sizeof(EpistemicBeliefRecord)) / (1024 * 1024);

            out << "  [BENCH 2] 100,000 Full Stateful Hash+Vault Encounters in N = 10,000 Metropolis (500 Active Fugitives):\n";
            out << "            Wall Time   : " << fmt_float(static_cast<float>(elapsed_ms), 3) << " ms\n";
            out << "            Throughput  : " << fmt_float(static_cast<float>(m_enc_per_sec), 2) << " Million stateful encounters/sec\n";
            out << "            Secrets Held: " << metro.vault.size() << " high-confidence unmaskings recorded in SparseEpistemicVault\n";
            out << "            RAM Used    : " << metro_soa_kb << " KB (SoA) + " << metro_sparse_kb
                << " KB (Sparse Vault) = " << (metro_soa_kb + metro_sparse_kb) << " KB total\n";
            out << "            Naive O(N^2): " << naive_dense_mb << " MB ("
                << (naive_dense_mb * 1024ULL) / std::max<std::size_t>(1, metro_soa_kb + metro_sparse_kb)
                << "x memory reduction achieved!)\n";
        }
        out << "====================================================================================================\n";
    }
} // namespace

int main(int argc, char** argv)
{
    std::string out_path = "simulation_chronicle_and_benchmarks.txt";
    for (int i = 1; i < argc; ++i)
    {
        if (std::string_view(argv[i]) == "--out" && i + 1 < argc)
        {
            out_path = argv[++i];
        }
    }

    TeePrinter out;
    out << "####################################################################################################\n";
    out << "# CAPITALIST 03 — TRACK 02 BLUE SKY R&D                                                            #\n";
    out << "# THREE-TIER EPISTEMIC, GODSEYE, BIOMETRIC DISGUISE & EMERGENT DOUBLE-ENTRY SOCIAL ENGINE (C++20)  #\n";
    out << "####################################################################################################\n\n";

    const int failures = run_unit_and_invariant_tests(out);
    run_ten_year_emergent_town_simulation(out);
    run_hardware_benchmarks(out);

    out.flush_to_file(out_path);
    std::cout << "\n[Saved complete report & chronicle to: " << out_path << "]\n";
    return (failures == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
