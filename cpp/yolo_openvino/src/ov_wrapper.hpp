// Cienka nakladka C++ na interfejs C biblioteki OpenVINO.
//
// Dlaczego interfejs C? OpenVINO z pip jest zbudowane kompilatorem MSVC i jego interfejs C++
// nie dziala z MinGW (g++). Interfejs C dziala z kazdym kompilatorem.
//
// Nakladka robi tylko dwie rzeczy:
//   1. zamienia kody bledow OpenVINO na wyjatki (funkcja check),
//   2. sama zwalnia obiekty OpenVINO, gdy nie sa juz potrzebne (Owned = std::unique_ptr).
#pragma once

#include <openvino/c/openvino.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace ovw {

inline void check(ov_status_e status, const std::string& what) {
    if (status != OK) {
        const char* details = ov_get_last_err_msg();
        throw std::runtime_error(what + ": " + ov_get_error_info(status) + "\n" + (details ? details : ""));
    }
}

// Wskaznik + funkcja OpenVINO, ktora go zwolni, np. Owned<ov_tensor_t> t(raw, ov_tensor_free).
template <typename T>
using Owned = std::unique_ptr<T, void (*)(T*)>;

// Napis od OpenVINO -> std::string (oryginal trzeba zwolnic przez ov_free).
inline std::string take_string(char* text) {
    std::string result = text;
    ov_free(text);
    return result;
}

// Tensor = tablica liczb o danym ksztalcie, np. zdjecie [1, 3, 640, 640].
class Tensor {
public:
    explicit Tensor(ov_tensor_t* tensor) : tensor_(tensor, ov_tensor_free) {}

    float* data() const {
        void* data = nullptr;
        check(ov_tensor_data(tensor_.get(), &data), "ov_tensor_data");
        return static_cast<float*>(data);
    }

    std::vector<int> shape() const {
        ov_shape_t shape;
        check(ov_tensor_get_shape(tensor_.get(), &shape), "ov_tensor_get_shape");
        std::vector<int> dims(shape.dims, shape.dims + shape.rank);
        ov_shape_free(&shape);
        return dims;
    }

private:
    Owned<ov_tensor_t> tensor_;
};

// Zapytanie = jedno uruchomienie sieci: wejscie -> obliczenia -> wyjscie.
class InferRequest {
public:
    explicit InferRequest(ov_infer_request_t* request) : request_(request, ov_infer_request_free) {}

    Tensor input() const {
        ov_tensor_t* tensor = nullptr;
        check(ov_infer_request_get_input_tensor(request_.get(), &tensor), "get_input_tensor");
        return Tensor(tensor);
    }

    Tensor output() const {
        ov_tensor_t* tensor = nullptr;
        check(ov_infer_request_get_output_tensor(request_.get(), &tensor), "get_output_tensor");
        return Tensor(tensor);
    }

    void infer() { check(ov_infer_request_infer(request_.get()), "infer"); }                    // licz i czekaj
    void start_async() { check(ov_infer_request_start_async(request_.get()), "start_async"); }  // licz w tle
    void wait() { check(ov_infer_request_wait(request_.get()), "wait"); }                       // czekaj na tlo

private:
    Owned<ov_infer_request_t> request_;
};

// Model skompilowany pod konkretne urzadzenie (CPU, GPU).
class CompiledModel {
public:
    explicit CompiledModel(ov_compiled_model_t* model) : model_(model, ov_compiled_model_free) {}

    InferRequest create_infer_request() const {
        ov_infer_request_t* request = nullptr;
        check(ov_compiled_model_create_infer_request(model_.get(), &request), "create_infer_request");
        return InferRequest(request);
    }

    // Ustawienie wybrane przez OpenVINO, np. ov_property_key_hint_inference_precision -> "f16".
    std::string property(const char* key) const {
        char* value = nullptr;
        check(ov_compiled_model_get_property(model_.get(), key, &value), key);
        return take_string(value);
    }

private:
    Owned<ov_compiled_model_t> model_;
};

class Core {
public:
    Core() : core_(nullptr, ov_core_free) {
        ov_core_t* core = nullptr;
        check(ov_core_create(&core), "ov_core_create");
        core_.reset(core);
    }

    // Dostepne urzadzenia, np. {"CPU", "GPU"}.
    std::vector<std::string> devices() const {
        ov_available_devices_t devices;
        check(ov_core_get_available_devices(core_.get(), &devices), "get_available_devices");
        std::vector<std::string> result(devices.devices, devices.devices + devices.size);
        ov_available_devices_free(&devices);
        return result;
    }

    // Pelna nazwa urzadzenia, np. "AMD Ryzen 7 5700U with Radeon Graphics".
    std::string device_name(const std::string& device) const {
        char* name = nullptr;
        check(ov_core_get_property(core_.get(), device.c_str(), ov_property_key_device_full_name, &name),
              "Nieznane urzadzenie " + device);
        return take_string(name);
    }

    // Wczytuje model (plik .xml, a .bin obok niego) i kompiluje go na urzadzenie.
    // hint: "LATENCY" = jedno zdjecie jak najszybciej, "THROUGHPUT" = jak najwiecej zdjec na sekunde.
    CompiledModel compile(const std::string& model_path, const std::string& device, const std::string& hint) const {
        ov_compiled_model_t* model = nullptr;
        check(ov_core_compile_model_from_file(core_.get(), model_path.c_str(), device.c_str(), 2, &model,
                                              ov_property_key_hint_performance_mode, hint.c_str()),
              "Nie mozna wczytac modelu " + model_path + " na " + device);
        return CompiledModel(model);
    }

private:
    Owned<ov_core_t> core_;
};

}  // namespace ovw
