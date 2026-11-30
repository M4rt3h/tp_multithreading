#include <chrono>
#include <iostream>
#include <vector>

#include <Eigen/Dense>
#include <cpr/cpr.h>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

class Task {
public:
  int identifier;
  int size;
  Eigen::MatrixXd a;
  Eigen::VectorXd b;
  Eigen::VectorXd x;
  double time;

  // Constructeur via size
  Task(int size, int identifier = 0)
      : identifier(identifier), size(size),
        a(Eigen::MatrixXd::Random(size, size)),
        b(Eigen::VectorXd::Random(size)), x(Eigen::VectorXd::Zero(size)),
        time(0.0) {}

  // Constructeur depuis JSON
  Task(const json &j) {
    identifier = j.at("identifier").get<int>();
    size = j.at("size").get<int>();
    time = j.at("time").get<double>();

    a.resize(size, size);
    const auto &a_json = j.at("a");
    for (int i = 0; i < size; ++i) {
      for (int k = 0; k < size; ++k) {
        a(i, k) = a_json[i][k].get<double>();
      }
    }

    b.resize(size);
    x.resize(size);
    const auto &b_json = j.at("b");
    const auto &x_json = j.at("x");
    for (int i = 0; i < size; ++i) {
      b(i) = b_json[i].get<double>();
      x(i) = x_json[i].get<double>();
    }
  }

  // Serialisation vers JSON
  json to_json() const {
    std::vector<std::vector<double>> a_vec(size, std::vector<double>(size));
    std::vector<double> b_vec(size);
    std::vector<double> x_vec(size);

    for (int i = 0; i < size; ++i) {
      b_vec[i] = b(i);
      x_vec[i] = x(i);
      for (int k = 0; k < size; ++k) {
        a_vec[i][k] = a(i, k);
      }
    }

    return json{{"identifier", identifier},
                {"size", size},
                {"a", a_vec},
                {"b", b_vec},
                {"x", x_vec},
                {"time", time}};
  }

  // Resolution de Ax = b
  void work() {
    auto start = std::chrono::high_resolution_clock::now();
    x = a.partialPivLu().solve(b);
    auto end = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed = end - start;
    time = elapsed.count();
  }
};

int main() {
  const std::string url = "http://localhost:8000";

  while (true) {
    cpr::Response r = cpr::Get(cpr::Url{url});
    if (r.status_code != 200) {
      std::cerr << "Erreur GET : " << r.status_code << std::endl;
      break;
    }

    Task task(json::parse(r.text));
    std::cout << "Resolution tache " << task.identifier << " (taille "
              << task.size << ")..." << std::endl;

    task.work();

    std::cout << "Tache " << task.identifier << " resolue en " << task.time
              << "s" << std::endl;

    cpr::Response post_r =
        cpr::Post(cpr::Url{url}, cpr::Body{task.to_json().dump()},
                  cpr::Header{{"Content-Type", "application/json"}});
    if (post_r.status_code != 200) {
      std::cerr << "Erreur POST : " << post_r.status_code << std::endl;
      break;
    }
  }

  return 0;
}
