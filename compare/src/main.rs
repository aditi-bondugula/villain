// Solves the same spots with villain and with postflop-solver, a separate open-source solver,
// and checks that they agree. Run from the compare folder, after `make` in the main one:
//     cargo run --release
//
// A spot can have several equilibria, so the exact mix of bets and checks can differ. What each
// player wins can't, so that is what decides whether the two agree.
use postflop_solver::*;
use serde_json::Value;
use std::process::Command;

const POT: i32 = 800; // divides evenly, because postflop-solver rounds bets to whole chips
const TARGET: f64 = 0.01; // both solve until exploitable for under this % of the pot

// name, board, out of position range, in position range, stack
const SPOTS: [(&str, &str, &str, &str, i32); 6] = [
    ("Any two cards", "Ks8d5c3h2d", "random", "random", 1600),
    ("Dry king high", "Ks8d5c3h2d", "22+,A2s+,K9s+,QTs+,JTs,T9s,98s,87s,76s,ATo+,KJo+,QJo", "22+,A2s+,K2s+,Q8s+,J8s+,T8s+,97s+,86s+,75s+,65s,A7o+,K9o+,QTo+,JTo", 1600),
    ("Flush possible", "QhTh7h4s2c", "22+,A2s+,K9s+,QTs+,JTs,T9s,98s,87s,76s,ATo+,KJo+", "22+,A2s+,K5s+,Q8s+,J8s+,T8s+,97s+,86s+,76s,A9o+,KTo+,QJo", 2400),
    ("Paired board", "JcJd6s5h2c", "66-22,AJs-A8s,KJs,QJs,JTs,87s,76s,65s,AJo,KJo", "TT+,AK,AQs,KJs+,J9s+,T9s,98s", 1600),
    ("Straight on board", "9c8d7h6s5c", "random", "TT+,AK,JTs,T9s,T2s", 800),
    ("Short stacks", "AsKd9c4h4s", "99+,A2s+,ATo+,KQ,QJs,JTs,T9s", "QQ-55,A9s-A2s,KT+,QTs+,J9s+", 300),
];

fn range(text: &str) -> Range {
    if text == "random" { Range::ones() } else { text.parse().unwrap() }
}

fn villain(board: &str, oop: &str, ip: &str, stack: i32) -> Value {
    let out = Command::new("../villain")
        .args(["--json", "--board", board, "--oop", oop, "--ip", ip, "--bets", "0.5,1", "--iters", "20000"])
        .args(["--pot", &POT.to_string(), "--stack", &stack.to_string(), "--target", &TARGET.to_string()])
        .output()
        .expect("run `make` in the main folder first");
    serde_json::from_slice(&out.stdout).expect("villain should print JSON")
}

fn reference(board: &str, oop: &str, ip: &str, stack: i32) -> PostFlopGame {
    let sizes = BetSizeOptions::try_from(("50%, 100%, a", "50%, 100%, a")).unwrap();
    let both = [sizes.clone(), sizes];
    let cards = CardConfig {
        range: [range(oop), range(ip)],
        flop: flop_from_str(&board[..6]).unwrap(),
        turn: card_from_str(&board[6..8]).unwrap(),
        river: card_from_str(&board[8..]).unwrap(),
    };
    let tree = TreeConfig {
        initial_state: BoardState::River,
        starting_pot: POT,
        effective_stack: stack,
        river_bet_sizes: both,
        ..Default::default()
    };
    let mut game = PostFlopGame::with_config(cards, ActionTree::new(tree).unwrap()).unwrap();
    game.allocate_memory(false);
    solve(&mut game, 20000, (POT as f64 * TARGET / 100.0) as f32, false);
    game.cache_normalized_weights();
    game
}

fn main() {
    println!("| Spot | Hands | Out of position wins: villain | postflop-solver | Gap, % of pot | Average gap per hand, % of pot | Bets: villain | postflop-solver |");
    println!("|---|---|---|---|---|---|---|---|");
    let mut worst: f64 = 0.0;
    for (name, board, oop, ip, stack) in SPOTS {
        let ours = villain(board, oop, ip, stack);
        let game = reference(board, oop, ip, stack);
        let percent = 100.0 / POT as f64;

        let mut value = [0.0; 2];
        let mut hand_gap = [0.0; 2];
        for (p, key) in ["hand_ev_oop", "hand_ev_ip"].into_iter().enumerate() {
            let weights = game.normalized_weights(p);
            let ev = game.expected_values(p);
            value[p] = compute_average(&ev, weights) as f64;
            let names = holes_to_strings(game.private_cards(p)).unwrap();
            assert_eq!(names.len(), ours[key].as_object().unwrap().len(), "{name}: different number of hands");
            let total: f64 = weights.iter().map(|&w| w as f64).sum();
            for ((hand, &theirs), &w) in names.iter().zip(&ev).zip(weights) {
                let mine = ours[key][hand].as_f64().unwrap_or_else(|| panic!("{name}: {hand} is missing"));
                hand_gap[p] += (mine - theirs as f64).abs() * w as f64 / total * percent;
            }
        }
        let actions = game.available_actions();
        assert_eq!(actions.len(), ours["actions"].as_array().unwrap().len(), "{name}: different bet sizes {actions:?}");
        // The first action is always a check, so everything else is a bet
        let count = game.private_cards(0).len();
        let their_bets = 1.0 - compute_average(&game.strategy()[..count], game.normalized_weights(0)) as f64;
        let our_bets = 1.0 - ours["actions"][0]["frequency"].as_f64().unwrap();
        let mine = ours["ev"][0].as_f64().unwrap() * percent;
        let gap = (mine - value[0] * percent).abs();
        worst = worst.max(gap);
        println!(
            "| {name} | {count} vs {} | {mine:.3}% | {:.3}% | {gap:.4} | {:.3} | {:.1}% | {:.1}% |",
            game.private_cards(1).len(), value[0] * percent, (hand_gap[0] + hand_gap[1]) / 2.0, 100.0 * our_bets, 100.0 * their_bets
        );
    }
    // Two strategies each within TARGET of equilibrium can differ in value by at most 2 x TARGET each
    println!("\nBiggest gap: {worst:.4}% of the pot");
    assert!(worst < 4.0 * TARGET, "the two solvers disagree");
    println!("The two solvers agree on every spot");
}
