#include "Output.h"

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
	if (m_vaccinated.is_open()) { m_vaccinated << m_governance->doses_given() << '\n'; }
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

void output::add_approval(const Approval* approval)
{
	m_approval = approval;
	m_approval_file.open(m_filepath + "/approval.csv");
	if (!m_approval_file) Log::error("COULD NOT CREATE AN OUTPUT FILE", __FILE__, __LINE__);
	write_approval_headings(m_approval_file);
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
