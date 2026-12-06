using Abp.Domain.Entities.Auditing;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class UomCode: FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
        [MaxLength(50)]
        public string Name { get; set; }
        [MaxLength(150)]
        public string Description { get; set; }
        public int MinimumCartQuantity { get; set; }
        public int TenantId { get; set; }

    }
}
