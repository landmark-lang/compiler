/* In my tutorials, I stopped at 41:30 */

use std::io;
// use rand::Rng;
use std::io::{Write, BufRead, BufReader, ErrorKind};
use std::fs::File;
use std::cmp::Ordering;

fn main() {
    // Prompt the user for his or her name.
    println!("What is your name?");

    // Where we would store the user's name.
    let mut name = String::new();

    // The greeting of the system
    let greeting = "Nice to meet you today.";

    io::stdin().read_line(&mut name)
        .expect("Didn't receive input");

    // Write this out to the user.
    println!("Hello, {}! {}", name.trim_end(), greeting);
}