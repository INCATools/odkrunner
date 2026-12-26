/*
 * ODK Runner
 * Copyright (C) 2024,2025,2026 Damien Goutte-Gattat
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 *   (1) Redistributions of source code must retain the above copyright
 *   notice, this list of conditions and the following disclaimer.
 *
 *   (2) Redistributions in binary form must reproduce the above
 *   copyright notice, this list of conditions and the following
 *   disclaimer in the documentation and/or other materials provided
 *   with the distribution.
 *
 *   (3) Neither the name of the copyright holder nor the names of its
 *   contributors may be used to endorse or promote products derived
 *   from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
 * OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY
 * WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "backend-native.h"

#include <string.h>
#include <memreg.h>
#include <xmem.h>

#include "procutil.h"
#include "util.h"

#define IMAGES_PATH "ontology-development-kit/images"

#if !defined(ODK_RUNNER_WINDOWS)

static int
prepare(odk_backend_t *backend, odk_run_config_t *cfg)
{
    char *imagesdir, *path, *resourcesdir;
    char *imagedir = NULL;
    char *version_fn = NULL;
    const char *odk_version;
    FILE *version_file;

    if ( ! (imagesdir = get_user_path(ODK_USERDIR_ENVS, IMAGES_PATH)) )
        return -1;

    xasprintf(&imagedir, "%s/%s/%s", imagesdir, cfg->image_name, cfg->image_tag);
    if ( directory_exists(imagedir) == -1 ) {
        size_t n;

        /*
         * We used to expect the image directory to be made of only the
         * image name, without the image tag; for compatibility, if
         * there is no directory under the name+tag combination, we try
         * to fall back to a directory named after the image name only.
         */
        n = strlen(imagesdir) + strlen(cfg->image_name) + 1;
        imagedir[n] = '\0';

        if ( directory_exists(imagedir) == -1 ) {
            free(imagesdir);
            free(imagedir);
            return -1;
        }
    }

    path = mr_sprintf(NULL, "%s/bin:%s", imagedir, getenv("PATH"));
    resourcesdir = mr_sprintf(NULL, "%s/resources", imagedir);

    odk_version = cfg->image_tag;
    xasprintf(&version_fn, "%s/ODK_VERSION", imagedir);
    if ( (version_file = fopen(version_fn, "r")) != NULL ) {
        char buffer[20];

        if ( get_line(version_file, buffer, sizeof(buffer)) != -1 )
            odk_version = mr_strdup(NULL, buffer);

        fclose(version_file);
    }

    free(imagesdir);
    free(imagedir);
    free(version_fn);

    odk_add_env_var(cfg, "PATH", path, 0);
    odk_add_env_var(cfg, "ODK_RESOURCES_DIR", resourcesdir, 0);
    odk_add_env_var(cfg, "ODK_VERSION", odk_version, 0);

    return 0;
}

static int
run(odk_backend_t *backend, odk_run_config_t *cfg, char **command)
{
    int rc;

    (void) backend;

    /* Setting up the environment */
    for ( int j = 0; j < cfg->n_env_vars; j++ ) {
        if ( cfg->env_vars[j].value != NULL )
#if defined(ODK_RUNNER_MACOS)
            setenv(cfg->env_vars[j].name, mr_strdup(NULL, cfg->env_vars[j].value), 1);
#else
            setenv(cfg->env_vars[j].name, cfg->env_vars[j].value, 1);
#endif
        else
            unsetenv(cfg->env_vars[j].name);
    }

    if ( cfg->flags & ODK_FLAG_TIMEDEBUG || cfg->flags & ODK_FLAG_SEEDMODE ) {
        /* In debug mode, the provided command line must be prefixed
         * with the time command; in seed mode, it must be prefixed with
         * the call to "odk.py seed". */
        char **argv, **cursor;
        size_t n = 0, i = 0;

        if ( cfg->flags & ODK_FLAG_TIMEDEBUG )
            n += 3;
        if ( cfg->flags & ODK_FLAG_SEEDMODE )
            n += 2;

        for ( cursor = &command[0]; *cursor; cursor++ )
            n += 1;

        argv = xmalloc(sizeof(char *) * n);
        if ( cfg->flags & ODK_FLAG_TIMEDEBUG ) {
            argv[i++] = "/usr/bin/time";
            argv[i++] = "-f";
            argv[i++] = "### DEBUG STATS ###\nElapsed time: %E\nPeak memory: %M kb";
        }
        if ( cfg->flags & ODK_FLAG_SEEDMODE ) {
            argv[i++] = "odk";   /* In native environments the odk script
                                    should always be in the PATH. */
            argv[i++] = "seed";
        }
        for ( cursor = &command[0]; *cursor; cursor++ )
            argv[i++] = *cursor;
        argv[i] = NULL;

        rc = spawn_process(argv);
        free(argv);
    } else
        /* We can use the provided command line as it is. */
        rc = spawn_process(command);

    return rc;
}

static int
close(odk_backend_t *backend)
{
    (void) backend;

    return 0;
}

#endif /* !ODK_RUNNER_WINDOWS */

int
odk_backend_native_init(odk_backend_t *backend)
{
#if defined(ODK_RUNNER_WINDOWS)
    errno = ENOSYS;
    return -1;
#else
    backend->prepare = prepare;
    backend->run = run;
    backend->close = close;

    backend->info.total_memory = get_physical_memory();

    return 0;
#endif
}
