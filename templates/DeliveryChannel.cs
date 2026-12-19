using Abp.Domain.Entities.Auditing;
using Castle.MicroKernel.SubSystems.Conversion;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.ComponentModel.DataAnnotations.Schema;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class DeliveryChannel : FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
        //bot selects any shipping method based local or intl
        [MaxLength(50)]
        public string Name { get; set; }
        [MaxLength(500)]
        public string Description { get; set; }
        public bool IsLocal { get; set; }
        [Column(TypeName = "jsonb")] public List<DeliveryZoneRate> ZoneRates { get; set; }
        public int TenantId { get; set; }
    }
}
