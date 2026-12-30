#include "Output.h"

#include <set>
#include <sstream>

#include "Editor.h"
#include "Simulation.h"
#include "setting_kind.h"

void output::open(std::ofstream& file, DATA state, const std::string& name)
{
	if (state == DATA::OFF)
	{
		return;
	}
	file.open(m_filepath + "/" + name + ".CVO");
	if (file.is_open() == false)
	{
		Log::error("COULD NOT CREATE AN OUTPUT FILE", __FILE__, __LINE__);
	}
}

void output::record()
{
	if (m_suceptible.is_open()) { m_suceptible << m_infection->num_sucept() << '\n'; }
	if (m_latent.is_open()) { m_latent << m_infection->num_latent() << '\n'; }
	if (m_infected.is_open()) { m_infected << m_infection->num_infected() << '\n'; }
	if (m_recovered.is_open()) { m_recovered << m_infection->num_recovered() << '\n'; }
	if (m_hospital.is_open()) { m_hospital << m_infection->num_in_hospital() << '\n'; }
	if (m_dead.is_open()) { m_dead << m_infection->num_dead() << '\n'; }
	if (m_level.is_open()) { m_level << m_governance->in_force().level << '\n'; }
	if (m_equipment.is_open()) { m_equipment << (long long)m_governance->ppe_in_store() << '\n'; }
	if (m_approval != nullptr && m_approval->day() != m_approval_written)
	{
		m_approval_written = m_approval->day();
		write_approval(m_approval_file, *m_approval);
	}
	if (m_money != nullptr && m_money->days_ended() != m_money_written)
	{
		m_money_written = m_money->days_ended();
		write_money(m_money_file, *m_money);
		if (m_benefits_file.is_open()) write_benefits(m_benefits_file, *m_money);
	}
	if (m_vaccinated.is_open()) { m_vaccinated << m_governance->doses_given() << '\n'; }
	if (m_simulation != nullptr) record_run();
}

void write_approval_headings(std::ostream& file)
{
	file << "day,approval,trust,worry,patience,money,fairness,fear,share with most fear,share of parts at 0 or 1,masks,no mixing,stay at home,"
		"vaccine,no mixing unasked,stay at home unasked,visibly ill,cases reported,share with no bed,"
		"off for fear,masks unasked\n";
}

void write_approval(std::ostream& file, const Approval& approval)
{
	approval_summary now = approval.summary();
	file << approval.day() << ',' << now.approval;
	for (double part : now.parts) file << ',' << part;
	file << ',' << now.fear << ',' << now.most_afraid << ',' << now.at_an_end;
	for (double share : now.follow) file << ',' << share;
	file << ',' << now.unasked[(size_t)choice::NO_MIXING] << ',' << now.unasked[(size_t)choice::STAY_AT_HOME] << ',' << now.news.visibly_ill << ','
		<< now.news.reported << ',' << now.news.no_bed << ',' << now.news.stayed_off << ',' << now.news.masked_unasked << '\n';
}

void write_money_headings(std::ostream& file)
{
	file << "day,average savings,homes with none,homes disgruntled,homes desperate,disgruntled,desperate,pay,furlough,sick pay,benefit,"
		"not paid of fines and losses,without work,jobs lost,jobs found,outings cut,pension\n";
}

void write_money(std::ostream& file, const Money& money)
{
	const money_day& now = money.today();
	file << money.days_ended() << ',' << now.average_savings << ',' << now.with_none << ',' << now.homes_disgruntled << ',' << now.homes_desperate
		<< ',' << now.disgruntled << ',' << now.desperate << ',' << now.pay << ',' << now.furlough << ',' << now.sick_pay << ',' << now.benefit
		<< ',' << now.not_paid << ',' << now.without_work << ',' << now.jobs_lost << ',' << now.jobs_found << ',' << now.outings_cut << ',' << now.pension << '\n';
}

void write_benefits_headings(std::ostream& file)
{
	file << "day,low pay,homes with low pay,child,homes with child,lost job,homes with lost job,pension top-up,homes with pension top-up,"
		"clawed back\n";
}

void write_benefits(std::ostream& file, const Money& money)
{
	const money_day& now = money.today();
	file << money.days_ended();
	for (size_t i = 0; i < benefit_settings::COUNT; i++) file << ',' << now.benefits_paid[i] << ',' << now.benefit_homes[i];
	file << ',' << now.clawed_back << '\n';
}

void write_true_crime(std::ostream& file, const Crime& crime, bool anyone_to_tell)
{
	const char* const CAME_TO[] = { "done", "no setting", "no target", "put off", "not following" };
	const char* const RULES[] = { "masks", "no mixing", "stay at home" };
	file << "offence,result,minute,offender,pressed,place,x,y,victim,household,about,arson,rule,victim saw,known,stranger saw,"
		"discovered,reported,recorded,hurt\n";
	for (const true_offence& one : crime.all())
	{
		file << name_of(one.what) << ',' << CAME_TO[(size_t)one.result] << ',' << one.minute << ',' << one.offender << ',' << one.pressed << ','
			<< one.place << ',' << one.x << ',' << one.y << ',' << one.victim << ',' << one.household << ',' << one.about << ',' << one.arson << ','
			<< (one.rule < 0 ? "" : RULES[one.rule]) << ',' << one.victim_saw << ',' << one.known << ',' << one.stranger_saw << ',';
		//an attempt that came to nothing has nothing to be found
		bool done = one.result == came_to::DONE;
		auto step = [&](int minute, const char* otherwise) { if (minute >= 0) file << minute; else if (done) file << otherwise; };
		step(one.discovered, one.never_found ? "never" : "not yet");
		for (int minute : { one.reported, one.recorded })
		{
			file << ',';
			if (!anyone_to_tell) file << "not recorded";
			else step(minute, "");
		}
		file << ',' << one.hurt << '\n';
	}
}

void output::write_crime(const Crime& crime, bool anyone_to_tell)
{
	std::ofstream daily(m_filepath + "/crime.csv");
	daily << "day,offence,chance usual,chance pushed,tried,committed,discovered,reported,recorded\n";
	for (size_t day = 0; day < crime.days().size(); day++)
	{
		const crime_day& one = crime.days()[day];
		for (size_t o = 0; o < crime_settings::DRAWN; o++)
		{
			daily << day << ',' << name_of((offence)o) << ',' << one.usual[o] << ',' << one.pushed[o] << ',' << one.tried[o] << ','
				<< one.committed[o] << ',' << one.discovered[o] << ',';
			if (anyone_to_tell) daily << one.reported[o] << ',' << one.recorded[o] << '\n';
			else daily << "not recorded,not recorded\n";
		}
	}

	std::ofstream truth(m_filepath + "/crime true.csv");
	write_true_crime(truth, crime, anyone_to_tell);

	std::ofstream police(m_filepath + "/crime recorded.csv"); //the police list only: nothing here that they do not know
	police << "number,offence,reported,place,x,y,victim,description,suspect\n";
	for (const police_record& one : crime.records())
	{
		police << one.number << ',' << name_of(one.what) << ',' << one.reported << ',' << one.place << ',' << one.x << ',' << one.y << ','
			<< one.victim << ',' << one.description << ',' << one.suspect << '\n';
	}
	if (!daily || !truth || !police) Log::error("COULD NOT WRITE THE RECORD OF CRIME", __FILE__, __LINE__);
}

void output::write_harm(const Harm& harm)
{
	std::ofstream file(m_filepath + "/crime harm.csv");
	file << "day,pay lost to crime,newly hurt,hurt,in a bed,no bed,cars gone,places shut,wary,friendships strained,fallen out,breaches,"
		"caught it,caught it during a breach\n";
	for (size_t day = 0; day < harm.days().size(); day++)
	{
		const harm_day& one = harm.days()[day];
		file << day << ',' << one.pay_lost << ',' << one.newly_hurt << ',' << one.hurt << ',' << one.in_a_bed << ',' << one.no_bed << ','
			<< one.cars_gone << ',' << one.places_shut << ',' << one.wary << ',' << one.strained << ',' << one.fallen_out << ','
			<< one.breaches << ',' << one.caught << ',' << one.caught_in_breach << '\n';
	}
	if (!file) Log::error("COULD NOT WRITE THE RECORD OF CRIME", __FILE__, __LINE__);
}

void output::write_police(const Police& police)
{
	std::ofstream daily(m_filepath + "/police.csv");
	daily << "day,taken on,open,officer hours,hours working,minutes bound,days waiting,nothing to go on,withdrawn,not identified,"
		"not caught,suspect died,out of time,arrests,held,no action,fined,prison,hours held with no officer,held infectious,"
		"caught in the station,no adult left at home,pay lost,rules noticed,rules fined\n";
	for (size_t day = 0; day < police.days().size(); day++)
	{
		const police_day& one = police.days()[day];
		daily << day << ',' << one.taken_on << ',' << one.open << ',' << one.officer_hours << ',' << one.hours_working << ','
			<< one.minutes_bound << ',' << one.days_waiting << ',' << one.nothing_to_go_on << ',' << one.withdrawn << ','
			<< one.not_identified << ',' << one.not_caught << ',' << one.suspect_died << ',' << one.out_of_time << ','
			<< one.arrests << ',' << one.held << ',' << one.no_action << ',' << one.fined << ',' << one.prison << ','
			<< one.hours_with_no_officer << ',' << one.held_infectious << ',' << one.caught_in_station << ',' << one.no_adult_at_home << ','
			<< one.pay_lost << ',' << one.rules_noticed << ',' << one.rules_fined << '\n';
	}

	std::ofstream cases(m_filepath + "/police cases.csv"); //-1 for whatever has not happened, and a suspect there is none of
	cases << "number,offence,reported,place,x,y,victim,description,suspect,stage,end,ended,officer minutes,arrested,let go\n";
	for (const police_case& file : police.cases())
	{
		const police_record& one = file.record;
		cases << one.number << ',' << name_of(one.what) << ',' << one.reported << ',' << one.place << ',' << one.x << ',' << one.y << ','
			<< one.victim << ',' << one.description << ',' << one.suspect << ',' << name_of(file.stage) << ',' << name_of(file.end) << ','
			<< (file.stage == case_stage::CLOSED ? (long long)file.ended : -1) << ',' << file.minutes << ',' << file.arrested << ','
			<< file.let_go << '\n';
	}
	if (!daily || !cases) Log::error("COULD NOT WRITE THE RECORD OF THE POLICE", __FILE__, __LINE__);
}

void output::add_approval(const Approval* approval)
{
	m_approval = approval;
	m_approval_file.open(m_filepath + "/approval.csv");
	if (!m_approval_file) Log::error("COULD NOT CREATE AN OUTPUT FILE", __FILE__, __LINE__);
	write_approval_headings(m_approval_file);
}

void output::add_money(const Money* money)
{
	m_money = money;
	m_money_file.open(m_filepath + "/money.csv");
	if (!m_money_file) Log::error("COULD NOT CREATE AN OUTPUT FILE", __FILE__, __LINE__);
	write_money_headings(m_money_file);
	if (!money->benefits()) return;
	m_benefits_file.open(m_filepath + "/benefits.csv");
	if (!m_benefits_file) Log::error("COULD NOT CREATE AN OUTPUT FILE", __FILE__, __LINE__);
	write_benefits_headings(m_benefits_file);
}

void output::write_transport(const RideRecord& rides, const scenario& town)
{
	if (town.stations.empty()) return;

	std::ofstream caught(m_filepath + "/transport infections.csv");
	caught << "minute,person,line,stop,vehicle,staff\n"; //numbered as they are in the scenario; -1 is none
	for (const RideRecord::infection& one : rides.infections())
	{
		caught << one.minute << ',' << one.person << ',' << one.line << ',' << one.stop << ',' << one.vehicle << ',' << one.staff << '\n';
	}

	std::ofstream trips(m_filepath + "/transport trips.csv");
	trips << "of,number,started,finished,went by car,lost,lost at stop,left behind\n";
	auto rows = [&](const char* of, const std::vector<RideRecord::trips>& all)
	{
		for (size_t i = 0; i < all.size(); i++)
		{
			const RideRecord::trips& one = all[i];
			trips << of << ',' << i << ',' << one.started << ',' << one.finished << ',' << one.went_by_car << ',' << one.lost << ','
				<< one.lost_at_stop << ',' << one.left_behind << '\n';
		}
	};
	rows("line", rides.by_line());
	rows("stop", rides.by_stop());
	if (!caught || !trips) Log::error("COULD NOT WRITE THE TRANSPORT RECORD", __FILE__, __LINE__);
}

void output::write_no_bed(const std::vector<Behaviour::went_without>& people)
{
	if (people.empty()) return;
	std::ofstream file(m_filepath + "/no hospital bed.csv");
	file << "minute,person\n";
	for (const Behaviour::went_without& one : people) file << one.minute << ',' << one.person << '\n';
	if (!file) Log::error("COULD NOT WRITE WHO HAD NO HOSPITAL BED", __FILE__, __LINE__);
}

void output::add_governance(const Governance* governance)
{
	m_governance = governance;
	open(m_level, DATA::ON, "level");
	open(m_equipment, DATA::ON, "equipment");
	open(m_vaccinated, DATA::ON, "vaccinated");
}

output::output(DATA s, DATA l, DATA i, DATA r, DATA hospital, DATA dead, std::shared_ptr<Infection> infection)
{
	m_infection = infection;

	std::string name = "Output/" + Log::current_time();
	m_filepath = name;
	std::filesystem::create_directories("Output");

	//two runs started in the same second must not share a folder
	for (int copy = 2; std::filesystem::create_directory(m_filepath) == false; copy++)
	{
		m_filepath = name + " (" + std::to_string(copy) + ")";
	}

	open(m_suceptible, s, "suceptible");
	open(m_latent, l, "latent");
	open(m_infected, i, "infected");
	open(m_recovered, r, "recovered");
	open(m_hospital, hospital, "hospital");
	open(m_dead, dead, "dead");
}

void output::write_prison(const Prison& prison)
{
	std::ofstream daily(m_filepath + "/prison.csv");
	daily << "day,outsiders inside,townspeople inside,waiting,guards on duty hours,hours with no guard,caught by outsiders,"
		"caught by guards,caught by prisoners,beds used by outsiders,turned away,turned away while an outsider had a bed,"
		"outsiders dead,townspeople dead,sentenced,released,released infectious,released early,jobs lost,"
		"no adult left at home,pay lost\n";
	for (size_t day = 0; day < prison.days().size(); day++)
	{
		const prison_day& one = prison.days()[day];
		daily << day << ',' << one.outsiders_inside << ',' << one.townspeople_inside << ',' << one.waiting << ','
			<< one.guard_minutes / 60.0 << ',' << one.minutes_unguarded / 60.0 << ',' << one.caught_by_outsiders << ','
			<< one.caught_by_guards << ',' << one.caught_by_prisoners << ',' << one.outsider_beds << ',' << one.turned_away << ','
			<< one.turned_away_outsider_in_bed << ',' << one.outsiders_dead << ',' << one.townspeople_dead << ',' << one.sentenced
			<< ',' << one.released << ',' << one.released_infectious << ',' << one.released_early << ',' << one.jobs_lost << ','
			<< one.no_adult_at_home << ',' << one.pay_lost << '\n';
	}

	std::ofstream sentences(m_filepath + "/prison sentences.csv"); //times are in minutes, and -1 is not yet
	sentences << "person,from,until,freed,how it ended,job lost\n";
	const char* const ENDS[] = { "still serving", "served", "freed early", "died" };
	for (const prisoner& one : prison.sentences())
	{
		sentences << one.person << ',' << one.since << ',' << one.until << ',' << one.freed << ',' << ENDS[(size_t)one.how] << ','
			<< one.lost_job << '\n';
	}
	if (!daily || !sentences) Log::error("COULD NOT WRITE THE RECORD OF THE PRISON", __FILE__, __LINE__);
}

//A value of a CSV file, in quotes if it needs them: the town's name may hold anything.
static std::string as_cell(const std::string& value)
{
	if (value.find_first_of(",\"\r\n") == std::string::npos) return value;
	std::string quoted = "\"";
	for (char c : value)
	{
		if (c == '"') quoted += '"';
		quoted += c;
	}
	return quoted + '"';
}

//The settings by name that are not as a new town has them. Those with lines of their own in run.csv are left out.
static std::vector<std::pair<std::string, std::string>> unusual_settings(const scenario& town)
{
	std::istringstream mine(describe_scenario(town)), usual(describe_scenario(scenario()));
	std::set<std::string> as_usual;
	for (std::string line; std::getline(usual, line);) as_usual.insert(line);

	std::vector<std::pair<std::string, std::string>> found;
	for (std::string line; std::getline(mine, line);)
	{
		size_t equals = line.find(" = ");
		if (equals == std::string::npos || as_usual.count(line)) continue;
		std::string name = line.substr(0, equals);
		if (name == "name" || name == "people" || name == "days" || name == "grid_size" || name == "metres_per_square") continue;
		found.push_back({ name, line.substr(equals + 3) });
	}
	return found;
}

void output::add_run(const Simulation& simulation, const scenario& town, unsigned int seed)
{
	m_simulation = &simulation;

	//those with no house are a home each, as their money is counted
	std::set<int> houses;
	size_t homeless = 0;
	for (const person_plan& person : simulation.population.people)
	{
		if (person.house == NOWHERE) homeless++;
		else houses.insert(person.house);
	}

	std::ofstream run(m_filepath + "/run.csv");
	run << "name,value\n";
	run << "town," << as_cell(town.name) << "\nseed," << seed << "\npeople," << town.people << "\nhomes," << houses.size() + homeless
		<< "\ndays," << town.days << "\ngrid size," << town.grid_size << "\nmetres to a square," << town.metres_per_square
		<< "\nfirst cases,1\nlatent minutes least," << town.disease.latent_min << "\nlatent minutes most," << town.disease.latent_max
		<< "\ninfectious minutes mean," << town.disease.infectious_mean << '\n';
	for (const auto& [name, value] : unusual_settings(town)) run << "setting " << name << ',' << as_cell(value) << '\n';

	std::ofstream places(m_filepath + "/places.csv");
	places << "place,type,x,y\n";
	for (size_t i = 0; i < simulation.places.count(); i++)
	{
		const Places::building& place = simulation.places.at(i);
		if (place.vehicle || place.car) continue; //they have no square of their own
		places << i << ',' << (place.station ? std::string("station") : type_name(place.type)) << ',' << place.x << ',' << place.y << '\n';
	}
	if (!run || !places) Log::error("COULD NOT WRITE WHAT RUN THIS IS", __FILE__, __LINE__);

	m_infections_file.open(m_filepath + "/infections.csv");
	m_infections_file << "minute,person,caught in,place,x,y\n";
	if (!m_infections_file) Log::error("COULD NOT CREATE AN OUTPUT FILE", __FILE__, __LINE__);
	if (simulation.governance == nullptr) return;
	m_events_file.open(m_filepath + "/events.csv");
	m_events_file << "minute,what,from,to\n";
	if (!m_events_file) Log::error("COULD NOT CREATE AN OUTPUT FILE", __FILE__, __LINE__);
}

void output::record_run()
{
	for (; m_infections_written < m_simulation->catchings.size(); m_infections_written++)
	{
		const catching& one = m_simulation->catchings[m_infections_written];
		m_infections_file << one.minute << ',' << one.person << ',' << KIND_NAMES[one.in] << ',' << one.place << ',' << one.x << ',' << one.y << '\n';
	}
	if (!m_events_file.is_open()) return;
	const std::vector<government_change>& changes = m_simulation->governance->changes();
	for (; m_events_written < changes.size(); m_events_written++)
	{
		const government_change& one = changes[m_events_written];
		m_events_file << one.minute << ',' << one.what << ',' << one.from << ',' << one.to << '\n';
	}
}
