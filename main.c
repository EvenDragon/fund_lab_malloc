#include <stddef.h>

typedef enum allocator_fit_mode
{
 ALLOCATOR_FIT_MODE_FIRST,
 ALLOCATOR_FIT_MODE_BEST,
 ALLOCATOR_FIT_MODE_WORST
} allocator_fit_mode;

typedef void *(*allocate_implementation)(void *buffer, size_t block_size);
typedef void (*deallocate_implementation)(void *buffer, void *to_deallocate);

typedef enum allocator_block_state
{
 ALLOCATOR_BLOCK_STATE_ANCILLARY,
 ALLOCATOR_BLOCK_STATE_OCCUPIED
} allocator_block_state;

typedef void *allocator_context;
typedef void *allocator_block;

int allocator_init(allocator_context init_context, allocator_context *to_init,
 allocate_implementation allocate, deallocate_implementation deallocate,
 size_t available_space_size, allocator_fit_mode initial_fit_mode);

int allocator_deinit(allocator_context *to_deinit);

int allocator_malloc(allocator_context context, size_t block_size,
 allocator_block *result_target);

int allocator_free(allocator_context context, allocator_block *to_deallocate);

int allocator_dump(allocator_context const custom_manager,
 void (*block_dump_callback)(allocator_context const custom_manager,
 void const *block_local_address_shift, size_t block_size,
 allocator_block_state block_state));

int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set);

int main(void)
{
    allocate_implementation test_allocate_impl;
    deallocate_implementation test_deallocate_impl;
    allocator_context ctxt;
    allocator_init(NULL, ctxt, test_allocate_impl, test_deallocate_impl, 1000, ALLOCATOR_FIT_MODE_FIRST);
    return 0;
}