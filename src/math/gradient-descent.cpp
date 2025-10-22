#include <emscripten/emscripten.h>
#include <cmath>
#include <cstdlib>
#include <vector>

extern "C" {

// Rosenbrock function: f(x) = sum(100*(x[i+1] - x[i]^2)^2 + (1 - x[i])^2)
// Global minimum at x[i] = 1 for all i, with f(x) = 0
double rosenbrock_function(const double* x, int n) {
    double sum = 0.0;
    for (int i = 0; i < n - 1; i++) {
        double term1 = x[i + 1] - x[i] * x[i];
        double term2 = 1.0 - x[i];
        sum += 100.0 * term1 * term1 + term2 * term2;
    }
    return sum;
}

// Gradient of Rosenbrock function
void rosenbrock_gradient(const double* x, double* grad, int n) {
    // Initialize gradient to zero
    for (int i = 0; i < n; i++) {
        grad[i] = 0.0;
    }
    
    // Compute gradient components
    for (int i = 0; i < n - 1; i++) {
        double xi = x[i];
        double xi_plus_1 = x[i + 1];
        
        // Gradient w.r.t. x[i]
        grad[i] += -400.0 * xi * (xi_plus_1 - xi * xi) - 2.0 * (1.0 - xi);
        
        // Gradient w.r.t. x[i+1]
        grad[i + 1] += 200.0 * (xi_plus_1 - xi * xi);
    }
}

// Deterministic LCG RNG identical to JavaScript implementation
static unsigned int lcg_seed = 12345;
static inline double lcg_rand01() {
    unsigned long long next = (unsigned long long)lcg_seed * 1103515245ull + 12345ull;
    lcg_seed = (unsigned int)(next & 0x7fffffffull);
    return (double)lcg_seed / 2147483647.0; // 0x7fffffff
}

// Initialize parameters with deterministic LCG values in range [-1, 1]
void initialize_parameters(double* x, int n) {
    lcg_seed = 12345; // reset seed for reproducibility
    for (int i = 0; i < n; i++) {
        x[i] = (lcg_rand01() - 0.5) * 2.0;
    }
}

// Gradient descent optimization
EMSCRIPTEN_KEEPALIVE
double* gradient_descent(int n_params, int n_iterations, double learning_rate) {
    if (n_params <= 1 || n_iterations <= 0) return nullptr;
    
    // Allocate memory for parameters and gradient
    double* x = (double*)malloc(n_params * sizeof(double));
    double* grad = (double*)malloc(n_params * sizeof(double));
    if (!x || !grad) {
        if (x) free(x);
        if (grad) free(grad);
        return nullptr;
    }
    
    // Initialize parameters
    initialize_parameters(x, n_params);
    
    // Gradient descent iterations
    for (int iter = 0; iter < n_iterations; iter++) {
        // Compute gradient
        rosenbrock_gradient(x, grad, n_params);
        
        // Update parameters: x = x - learning_rate * gradient
        for (int i = 0; i < n_params; i++) {
            x[i] -= learning_rate * grad[i];
        }
    }
    
    // Free gradient memory
    free(grad);
    
    // Return optimized parameters
    return x;
}

// Evaluate Rosenbrock function at given point
EMSCRIPTEN_KEEPALIVE
double evaluate_rosenbrock(const double* x, int n) {
    return rosenbrock_function(x, n);
}

// Run complete gradient descent optimization and return results
EMSCRIPTEN_KEEPALIVE
double* run_gradient_descent(int n_params, int n_iterations) {
    if (n_params <= 1 || n_iterations <= 0) return nullptr;
    
    // Use adaptive learning rate based on problem size
    double learning_rate = 0.001 / sqrt(n_params);
    
    // Allocate memory for results: [final_cost, convergence_rate, avg_param_value, param1, param2, ..., paramN]
    double* results = (double*)malloc((n_params + 3) * sizeof(double));
    if (!results) return nullptr;
    
    // Run gradient descent
    double* optimized_params = gradient_descent(n_params, n_iterations, learning_rate);
    if (!optimized_params) {
        free(results);
        return nullptr;
    }
    
    // Compute final cost
    double final_cost = rosenbrock_function(optimized_params, n_params);
    
    // Compute average parameter value (should be close to 1.0 for good convergence)
    double avg_param = 0.0;
    for (int i = 0; i < n_params; i++) {
        avg_param += optimized_params[i];
    }
    avg_param /= n_params;
    
    // Compute convergence rate (how close we are to the optimal solution)
    double convergence_rate = 1.0 / (1.0 + final_cost); // Range [0, 1], 1 = perfect convergence
    
    // Store results
    results[0] = final_cost;
    results[1] = convergence_rate;
    results[2] = avg_param;
    
    // Store optimized parameters
    for (int i = 0; i < n_params; i++) {
        results[i + 3] = optimized_params[i];
    }
    
    // Free optimized parameters
    free(optimized_params);
    
    return results;
}

// Run gradient descent starting from provided initial parameters
EMSCRIPTEN_KEEPALIVE
double* run_gradient_descent_with_init(const double* x_init, int n_params, int n_iterations) {
    if (n_params <= 1 || n_iterations <= 0 || x_init == nullptr) return nullptr;

    double learning_rate = 0.001 / sqrt(n_params);

    double* results = (double*)malloc((n_params + 3) * sizeof(double));
    if (!results) return nullptr;

    // Allocate working copy of parameters and gradient
    double* x = (double*)malloc(n_params * sizeof(double));
    double* grad = (double*)malloc(n_params * sizeof(double));
    if (!x || !grad) {
        if (x) free(x);
        if (grad) free(grad);
        free(results);
        return nullptr;
    }

    // Copy initial parameters
    for (int i = 0; i < n_params; i++) {
        x[i] = x_init[i];
    }

    // Gradient descent iterations
    for (int iter = 0; iter < n_iterations; iter++) {
        rosenbrock_gradient(x, grad, n_params);
        for (int i = 0; i < n_params; i++) {
            x[i] -= learning_rate * grad[i];
        }
    }

    // Compute final cost and averages
    double final_cost = rosenbrock_function(x, n_params);
    double avg_param = 0.0;
    for (int i = 0; i < n_params; i++) {
        avg_param += x[i];
    }
    avg_param /= n_params;
    double convergence_rate = 1.0 / (1.0 + final_cost);

    results[0] = final_cost;
    results[1] = convergence_rate;
    results[2] = avg_param;
    for (int i = 0; i < n_params; i++) {
        results[i + 3] = x[i];
    }

    free(x);
    free(grad);
    return results;
}

// Run gradient descent using a deterministic LCG seed (no JS heap interaction needed)
EMSCRIPTEN_KEEPALIVE
double* run_gradient_descent_with_seed(int seed, int n_params, int n_iterations) {
    if (n_params <= 1 || n_iterations <= 0) return nullptr;

    // Set seed and learning rate
    lcg_seed = (unsigned int)(seed & 0x7fffffff);
    double learning_rate = 0.001 / sqrt(n_params);

    // Allocate results and working buffers
    double* results = (double*)malloc((n_params + 3) * sizeof(double));
    if (!results) return nullptr;

    double* x = (double*)malloc(n_params * sizeof(double));
    double* grad = (double*)malloc(n_params * sizeof(double));
    if (!x || !grad) {
        if (x) free(x);
        if (grad) free(grad);
        free(results);
        return nullptr;
    }

    // Initialize parameters deterministically using the same LCG
    for (int i = 0; i < n_params; i++) {
        x[i] = (lcg_rand01() - 0.5) * 2.0;
    }

    // Gradient descent
    for (int iter = 0; iter < n_iterations; iter++) {
        rosenbrock_gradient(x, grad, n_params);
        for (int i = 0; i < n_params; i++) {
            x[i] -= learning_rate * grad[i];
        }
    }

    // Compute outputs
    double final_cost = rosenbrock_function(x, n_params);
    double avg_param = 0.0;
    for (int i = 0; i < n_params; i++) {
        avg_param += x[i];
    }
    avg_param /= n_params;
    double convergence_rate = 1.0 / (1.0 + final_cost);

    results[0] = final_cost;
    results[1] = convergence_rate;
    results[2] = avg_param;
    for (int i = 0; i < n_params; i++) {
        results[i + 3] = x[i];
    }

    free(x);
    free(grad);
    return results;
}

// Free memory allocated for gradient descent results
EMSCRIPTEN_KEEPALIVE
void free_gradient_descent_data(double* data) {
    if (data) {
        free(data);
    }
}

// Get the theoretical minimum value (always 0 for Rosenbrock)
EMSCRIPTEN_KEEPALIVE
double get_theoretical_minimum() {
    return 0.0;
}

// Get the theoretical optimal parameters (always 1.0 for all parameters in Rosenbrock)
EMSCRIPTEN_KEEPALIVE
double get_theoretical_optimal_param() {
    return 1.0;
}

// Entry point function to run the gradient descent test and return statistics
EMSCRIPTEN_KEEPALIVE
double* run_gradient_descent_test(int n_iterations, int n_params) {
    if (n_params <= 1 || n_iterations <= 0) return nullptr;
    
    // Use adaptive learning rate based on problem size
    double learning_rate = 0.001 / sqrt(n_params);
    
    // Run gradient descent
    double* optimized_params = gradient_descent(n_params, n_iterations, learning_rate);
    if (!optimized_params) return nullptr;
    
    // Compute final cost
    double final_cost = rosenbrock_function(optimized_params, n_params);
    
    // Compute average parameter value (should be close to 1.0 for good convergence)
    double avg_param = 0.0;
    for (int i = 0; i < n_params; i++) {
        avg_param += optimized_params[i];
    }
    avg_param /= n_params;
    
    // Compute convergence rate (how close we are to the optimal solution)
    double convergence_rate = 1.0 / (1.0 + final_cost); // Range [0, 1], 1 = perfect convergence
    
    // Allocate memory for results: [final_cost, convergence_rate, avg_param, first_param]
    double* results = (double*)malloc(4 * sizeof(double));
    if (!results) {
        free(optimized_params);
        return nullptr;
    }
    
    results[0] = final_cost;
    results[1] = convergence_rate;
    results[2] = avg_param;
    results[3] = optimized_params[0];
    
    // Free optimized parameters
    free(optimized_params);
    
    return results;
}

} // extern "C"
