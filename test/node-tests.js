const fs = require('fs');
const path = require('path');
const { TestRunner } = require('./runner');
const MatrixMultiplication = require('../js/math/matrix-multiply');

// Import the compiled WebAssembly modules
const MatrixMultiplyWasmModule = require('../build/node/matrix-multiply.js');

/**
 * Create a WebAssembly module wrapper
 * @param {Object} wasmInstance - The WebAssembly instance
 * @returns {Object} Wrapped module with runAlgorithm function
 */
function createWasmModule(wasmInstance) {
    return {
        runAlgorithm: async (input) => {
            try {
                const size = typeof input === 'object' ? input.size : input;
                if (size <= 0) return null;
                
                const multiplyMatrices = wasmInstance.cwrap('multiply_matrices', 'number', ['number', 'number', 'number']);
                const freeMatrix = wasmInstance.cwrap('free_matrix', null, ['number']);
                
                // Expect deterministic matrices A and B passed in
                const A = input && input.A;
                const B = input && input.B;
                if (!A || !B) {
                    throw new Error('Deterministic matrices A and B must be provided');
                }
                
                // Flatten matrices
                const flatA = new Float64Array(size * size);
                const flatB = new Float64Array(size * size);
                for (let i = 0; i < size; i++) {
                    flatA.set(A[i], i * size);
                    flatB.set(B[i], i * size);
                }
                
                // Allocate and copy to WASM heap
                const bytes = size * size * 8;
                const ptrA = wasmInstance._malloc(bytes);
                const ptrB = wasmInstance._malloc(bytes);
                if (!ptrA || !ptrB) throw new Error('WASM memory allocation failed');
                wasmInstance.HEAPF64.set(flatA, ptrA >> 3);
                wasmInstance.HEAPF64.set(flatB, ptrB >> 3);
                
                // Compute C = A x B
                const resultPtr = multiplyMatrices(ptrA, ptrB, size);
                
                // Free inputs
                wasmInstance._free(ptrA);
                wasmInstance._free(ptrB);
                
                if (!resultPtr) {
                    throw new Error('Matrix multiplication failed');
                }
                
                // Read result and free
                const result = new Float64Array(wasmInstance.HEAPF64.buffer, resultPtr, size * size);
                const matrixResult = Array(size).fill().map((_, i) => 
                    Array.from(result.slice(i * size, (i + 1) * size))
                );
                freeMatrix(resultPtr);
                
                return matrixResult;
            } catch (error) {
                console.error('Error in WebAssembly algorithm:', error);
                throw error;
            }
        }
    };
}

/**
 * Matrix multiplication test
 * @param {TestRunner} runner - The test runner instance
 */
async function runMatrixMultiplicationTest(runner) {
    // Create a JavaScript implementation
    const jsModule = new MatrixMultiplication();
    
    // Strict validator: compare a sample of elements
    const validator = (wasmResult, jsResult) => {
        if (!Array.isArray(wasmResult) || !Array.isArray(jsResult)) {
            return { success: false, discrepancies: ['Results are not matrices'] };
        }
        if (wasmResult.length !== jsResult.length) {
            return { success: false, discrepancies: ['Matrix dimensions do not match'] };
        }
        const n = wasmResult.length;
        const sampleSize = Math.min(10, n);
        const tolerance = 1e-4;
        const discrepancies = [];
        for (let i = 0; i < sampleSize; i++) {
            for (let j = 0; j < sampleSize; j++) {
                const a = wasmResult[i][j];
                const b = jsResult[i][j];
                if (Math.abs(a - b) > tolerance) {
                    discrepancies.push(`Mismatch at [${i}][${j}]: wasm=${a}, js=${b}`);
                    if (discrepancies.length >= 3) break;
                }
            }
            if (discrepancies.length >= 3) break;
        }
        return { success: discrepancies.length === 0, discrepancies };
    };
    
    // Define test sizes
    const sizes = {
        small: 50,
        medium: 500,
        large: 2000
    };
    
    // Deterministic LCG helper
    function createLCG(seed) {
        let s = seed >>> 0;
        return {
            next() {
                s = (Math.imul(s, 1103515245) + 12345) & 0x7fffffff;
                return s / 0x7fffffff;
            }
        };
    }
    function generateMatrix(n, rng) {
        const M = new Array(n);
        for (let i = 0; i < n; i++) {
            const row = new Array(n);
            for (let j = 0; j < n; j++) {
                row[j] = (rng.next() - 0.5) * 2.0 * 100.0; // range [-100, 100]
            }
            M[i] = row;
        }
        return M;
    }
    
    // Run tests for each size with deterministic A/B
    for (const [sizeName, size] of Object.entries(sizes)) {
        console.log(`\nRunning ${sizeName} matrix multiplication test (${size}x${size}) with deterministic inputs...`);
        const rng = createLCG(42);
        const A = generateMatrix(size, rng);
        const B = generateMatrix(size, rng);
        const testData = { size, A, B };
        await runner.runTest(
            'Matrix Multiplication',
            'math',
            sizeName,
            testData,
            10,
            validator
        );
    }
}

/**
 * Main function to run all benchmark tests
 */
async function runAllTests() {
    // Create results directory
    const resultsDir = path.join(__dirname, '..', 'results');
    if (!fs.existsSync(resultsDir)) {
        fs.mkdirSync(resultsDir, { recursive: true });
    }
    
    // Create a timestamp for the results
    const timestamp = new Date().toISOString().replace(/[:.]/g, '-');
    const resultsFile = path.join(resultsDir, `node-benchmark-${timestamp}.json`);
    
    // Initialize results object
    const results = {
        timestamp: new Date().toISOString(),
        environment: {
            platform: 'Node.js',
            specs: {
                version: process.version,
                platform: process.platform,
                arch: process.arch,
                cpus: require('os').cpus(),
                totalMemory: require('os').totalmem(),
                freeMemory: require('os').freemem()
            }
        },
        results: []
    };
    
    // Write initial results file
    fs.writeFileSync(resultsFile, JSON.stringify(results, null, 2));
    
    console.log('Starting WebAssembly vs JavaScript benchmarks...');
    console.log('Environment: Node.js');
    console.log('======================================');
    
    try {
        // Initialize WebAssembly module
        console.log('Initializing WebAssembly module...');
        const wasmInstance = await (MatrixMultiplyWasmModule.default ? MatrixMultiplyWasmModule.default() : MatrixMultiplyWasmModule());
        console.log('WebAssembly module initialized successfully');
        
        // Create wrapped WebAssembly module
        const wasmModule = createWasmModule(wasmInstance);
        
        // Create JavaScript implementation
        const jsModule = new MatrixMultiplication();
        
        // Create a test runner with both implementations
        const runner = new TestRunner(wasmModule, jsModule);
        
        // Override the exportResults method to write incrementally
        runner.exportResults = (metrics) => {
            results.results.push(metrics);
            fs.writeFileSync(resultsFile, JSON.stringify(results, null, 2));
            console.log(`Results updated for ${metrics.algorithm} (${metrics.size})`);
        };
        
        // Run Matrix Multiplication test
        console.log('Running Matrix Multiplication benchmarks...');
        await runMatrixMultiplicationTest(runner);
        
        console.log('======================================');
        console.log('All benchmarks completed.');
        console.log(`Results saved to: ${resultsFile}`);
    } catch (error) {
        console.error('Error during test execution:', error);
        throw error;
    }
}

// Run all tests
runAllTests().catch(error => {
    console.error('Error running benchmarks:', error);
    process.exit(1);
});
