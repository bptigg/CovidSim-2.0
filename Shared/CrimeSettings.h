#pragma once

// What a scenario says about crime.
//
// Hardly a figure here has data behind it that anyone has checked. Those marked [G] are guesses, [U] have a source that
// nobody has checked, and [R] were ruled, with no source. All are to be varied: see "Crime" in CovidSim/MODEL.md.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Saved by number: add to the end, never renumber. Looting will be 8, and is never drawn daily.
enum class offence : uint8_t { RULE_BREAKING = 0, BURGLARY = 1, SHOPLIFTING = 2, THEFT = 3, CAR_THEFT = 4, ASSAULT = 5,
	DAMAGE = 6, DISORDER = 7, COUNT };

// As it is written in files and on command lines.
const char* name_of(offence what);

struct crime_settings
{
	static const size_t DRAWN = 8; // the offences that people may intend on any day

	bool offences = false; // whether offences happen and are counted; later switches go after this one
	// What offences do. None does anything unless they happen, and each works without the others.
	bool breaches = false; // whoever breaks a rule ignores it until midnight
	bool effects = false;  // losses, injuries, cars gone, places shut by fire, lost trust and damaged friendships
	bool wariness = false; // victims of theft and assault go out less for a while
	// What is done about them. Police do nothing without a police station on the map.
	bool police = false;     // recorded crime is taken on as cases, and whoever is found is arrested
	bool rule_fines = false; // and they warn or fine whoever they notice breaking a rule, if there is a government
	bool prison_on = true;   // there is a prison off the map, with outsiders and guards; counts only with police on

	// The lists are in the order of the offences above.
	// The chance each day that an average adult intends it. [G] Placeholders until they are solved for.
	double rates[DRAWN] = { 0.01, 0.0001, 0.0001, 0.0001, 0.0001, 0.0001, 0.0001, 0.0001 };
	// The chance that it is reported once discovered. Rule-breaking [R]; shoplifting and disorder [G]; the rest [U],
	// England and Wales 2009/10.
	double reports[DRAWN] = { 0, 0.84, 0.5, 0.33, 0.9, 0.39, 0.35, 0.5 };
	// The chance that police write a report down. [R] Stays 1 until checked: burglary 0.89, damage 0.86 and violence 0.67
	// were found in 2014 [U].
	double writes_down[DRAWN] = { 1, 1, 1, 1, 1, 1, 1, 1 };

	double reports_arson = 0.9; // [G]
	double uneven = 0.5;        // [G] how long-tailed it is who offends with nothing pushing them; 0 for everyone alike

	// How much more often the most pushed offend: at 1, as often again as average. [G] Off unless a scenario asks.
	double by_approval = 0;
	double by_hardship = 0;
	double by_friends = 0; // having lately seen a friend do it

	double hardship_at = 10;   // [G] days' pay lost at which hardship pushes hardest
	double friends_for = 7;    // [G] days that a friend seen doing it counts
	double reach = 800;        // [G] metres that anyone looks for a target
	double near = 10;          // [G] metres within which people out of doors are together
	double someone_in = 0.3;   // [G] the chance of going ahead with a burglary when someone is in
	double about_halves = 2;   // [G] people about that halve damage or car theft; 0 for none
	double staff_halve = 0.5;  // [G] staff for each customer that halves shoplifting; 0 for none
	double staff_notice = 0.2; // [G]
	double victim_sees = 0.3;  // [G] the chance that someone sees a theft from them
	double other_sees = 0.2;   // [G] and that anyone else there sees what is done
	double gathering = 10;     // [G] adults in one place before there can be disorder
	double arson = 0.02;       // [G] the share of damage that is arson
	double sleeps_from = 1320; // [G] minutes after midnight
	double sleeps_until = 420;

	// Harm. A day's pay is one earner's.
	double losses = 1;             // [G] times every loss of money
	double loss_burglary = 1;      // [G] days' pay, and the next two
	double loss_theft = 0.2;       // [G]
	double loss_damage = 0.5;      // [G]
	double violence = 0.1;         // [G] the chance that a burglary with an awake grown-up in hurts one of them
	double injury = 0.42;          // [U] assaults that injure, England and Wales, year to March 2023
	double hurt_from = 3, hurt_to = 10;     // [G] days off
	double hurt_by_fire = 0.05;    // [G] each grown-up inside
	double need_bed = 0.05;        // [G]
	double bed_from = 2, bed_to = 5;        // [G] days
	double no_car_from = 3, no_car_to = 14; // [G] days
	double shut_from = 3, shut_to = 14;     // [G] days
	double wary_to = 14;           // [G] most days that a victim is wary
	double wary_trips = 0.5;       // [G] the share of optional trips still made
	double trust_loss = 0.02;      // [G] of the trust part of approval
	double again = 0;              // [G] extra pull of a home burgled lately: at 1 it is twice as likely
	double again_for = 30;         // [G] days
	double friend_arson = 0.8, friend_assault = 0.6, friend_theft = 0.5, friend_damage = 0.4; // [G] strength lost
	double friend_mends = 0.005;   // [G] a day

	// Police. None of these counts unless police is on. With no government the level is 0.5, violence comes first and nobody
	// is fined for breaking a rule: see plan_for in Police.h.
	double police_level = 0.5; // [G] the share of duty time spent on crime
	double police_first[DRAWN] = { 0, 0, 0, 0, 0, 1, 0, 0 }; // [R] which offences come first, 0 or 1 each: violence
	double screen_minutes = 10, case_minutes = 240, arrest_minutes = 120; // [G] of an officer's time, at level 1
	double withdraw_assault = 0.4; // [U] victims who drop it: assault
	double withdraw = 0.2;         // [G] and other crimes with a victim
	double withdraw_known = 1.5;   // [G] times that, if the victim or witness knew who did it
	double found_stranger = 0.1;   // [G] the chance of finding a suspect whom a stranger saw
	double found_unseen = 0.02;    // [G] or that nobody saw
	double case_days = 28;         // [G] a case untouched for this long is closed
	double held_from = 6, held_to = 22; // hours held: the average, 14, is [U], the spread [G]; never over 24 [R]
	double punished = 0.5;         // [U] the share of holdings that end in a fine or prison
	double prison = 0.2;           // [G] and that end in prison, for serious and repeat crimes
	double fine = 1;               // [G] days' pay
	double rule_noticed = 0.02, rule_fined = 0.5; // [G] breaches noticed by a free officer, and of those, fined
	double rule_minutes = 15;      // [G] the officer is busy
	double rule_fine = 0.5;        // [G] days' pay
	double rule_fairness = 0.02;   // [G] off how fairly the person fined feels treated
	double reports_by_approval = 0; // [G] how far reporting falls as approval falls
	double deterrence = 0;         // [G] how far police put people off what they are pushed to
	double station_spread = 1;     // [G] times infection indoors, in a police station
	double casework_time = 1.0 / 3; // [G] the share of officers' time on cases that is kept for casework

	// Prison. None of these counts unless police and prison are on. "prison.something" in files and on command lines.
	// Days really served for each offence, in the order of the lists above: burglary and shoplifting [U], the rest [G].
	double prison_sentence[DRAWN] = { 0, 200, 20, 70, 70, 70, 70, 70 };
	double prison_sentence_arson = 210;  // [U]
	double prison_sentence_injury = 140; // [U] an assault that injured
	double prison_speed = 10;            // [R] sentences run this many times faster
	double prison_shortest = 2;          // [G] days
	double prison_job_lost = 0.67;       // [R]
	// [R] -1 for 20 places, 16 outsiders and 5 guards for each full 600 people, and at least one lot
	double prison_places = -1, prison_outsiders = -1, prison_staff = -1;
	double prison_start_infected = 0;    // outsiders who start ill
	double prison_cell = 2;              // [G] people to a cell
	double prison_spread = 1;            // [R] times infection inside: stands in for the usual 28
	double prison_airing = 1, prison_close = 1; // [G] times a hospital ward's
	double prison_age_from = 25, prison_age_to = 64; // [G] outsiders' ages
	double prison_pay_after = 1;         // [G] 1 for pay lost with a job still counting after release, 0 for not

	bool operator==(const crime_settings&) const = default;
};

// Every number that is not in one of the three lists, in the order they are saved in: only ever added to.
std::vector<double*> each_number(crime_settings& crime);
std::vector<const double*> each_number(const crime_settings& crime);

// An empty string if the settings make sense, or a sentence saying what is wrong.
std::string check_crime(const crime_settings& crime);
