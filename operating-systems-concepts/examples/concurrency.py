import asyncio
import time

async def fetchService(name: str, delay: float) -> str:
    # Simulates non-blocking network I/O where control yields to the event loop
    await asyncio.sleep(delay)
    return f"{name} ready after {delay:.1f}s"

async def main() -> None:
    start = time.perf_counter()

    # Tasks are structured concurrently within a single thread
    results = await asyncio.gather(
        fetchService("auth-service", 0.5),
        fetchService("billing-service", 0.5),
        fetchService("inventory-service", 0.5), 
    )

    elapsed = time.perf_counter() - start
    for item in results:
        print(item)
    print(f"Total elapsed time: {elapsed:.2f}s")

if __name__ == "__main__":
    asyncio.run(main()) 